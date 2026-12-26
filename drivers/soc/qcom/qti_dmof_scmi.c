// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries.
 */

#include <linux/completion.h>
#include <linux/cpu.h>
#include <linux/cpu_phys_log_map.h>
#include <linux/err.h>
#include <linux/errno.h>
#include <linux/kernel.h>
#include <linux/kthread.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/pm_wakeup.h>
#include <linux/qcom_scmi_vendor.h>
#include <linux/sched.h>
#include <linux/scmi_protocol.h>
#include <linux/slab.h>
#include <linux/wait.h>
#include <uapi/linux/sched/types.h>

#define DMOF_ALGO_STR	(0x444D4F46) /* DMOF (Disable Memcpy Optimization Feature) ASCII */

enum dmof_param_ids {
	PARAM_DISABLE_DMOF = 1,
};

struct dmof_worker {
	struct qcom_dmof_dd *dd;
	struct task_struct *task;
	struct wakeup_source *ws;
	wait_queue_head_t waitq;
	struct completion done;
	unsigned int cpu;
	bool online;
	bool pending;
	bool write;
	u32 data;
	int result;
	u32 curr_val;
	u32 previous;
	bool known;
};

struct qcom_dmof_dd {
	struct device *dev;
	struct scmi_device *scmi;
	struct scmi_protocol_handle *ph;
	const struct qcom_scmi_vendor_ops *ops;
	struct dmof_worker *workers;
	struct mutex lock;
	int hp_state;
	u32 val;
	bool retry;
};

/*
 * The CPU hotplug callbacks have no device argument. Publish one owner
 * while registered and serialize changes with the CPU hotplug lock.
 */
static DEFINE_MUTEX(dmof_owner_lock);
static struct qcom_dmof_dd *dmof_owner;

static int dmof_transfer(struct dmof_worker *worker)
{
	struct qcom_dmof_dd *dd = worker->dd;
	u32 buf[2];
	int ret;

	if (get_cpu() != worker->cpu) {
		put_cpu();
		return -ENODEV;
	}
	put_cpu();

	ret = cpu_logical_to_phys(worker->cpu);
	if (ret < 0)
		return ret;
	buf[0] = ret;
	__pm_stay_awake(worker->ws);
	if (worker->write) {
		buf[1] = cpu_to_le32(worker->data);
		ret = dd->ops->set_param(dd->ph, buf, DMOF_ALGO_STR,
					 PARAM_DISABLE_DMOF, sizeof(buf));
	} else {
		ret = dd->ops->get_param(dd->ph, buf, DMOF_ALGO_STR,
					 PARAM_DISABLE_DMOF, sizeof(u32), sizeof(u32));
		if (!ret)
			worker->data = le32_to_cpu(buf[0]) & 1;
	}
	__pm_relax(worker->ws);

	return ret;
}

static int qcom_dmof_kthread_fn(void *data)
{
	struct dmof_worker *worker = data;

	for (;;) {
		/* Acquire the command published by dmof_request(). */
		wait_event(worker->waitq, smp_load_acquire(&worker->pending) ||
			   kthread_should_stop() || kthread_should_park());
		if (kthread_should_stop())
			return 0;
		if (kthread_should_park()) {
			kthread_parkme();
			continue;
		}

		worker->result = dmof_transfer(worker);
		WRITE_ONCE(worker->pending, false);
		complete(&worker->done);
	}
}

/*
 * One synchronous request per worker under dd->lock or CPU hotplug exclusion.
 * Do not let a signal abandon a live request or let a failed transfer kill
 * the worker. The SCMI transport owns the timeout for each transfer.
 */
static int dmof_request(struct dmof_worker *worker, bool write, u32 data)
{
	reinit_completion(&worker->done);
	worker->write = write;
	worker->data = data;
	/* Publish both fields before the worker checks pending. */
	smp_store_release(&worker->pending, true);
	wake_up(&worker->waitq);
	wait_for_completion(&worker->done);
	if (worker->result < 0)
		return worker->result;

	worker->curr_val = worker->data;
	worker->known = true;
	return 0;
}

static ssize_t disable_memcpy_optimization_store(struct device *dev,
		struct device_attribute *attr, const char *buf, size_t count)
{
	struct qcom_dmof_dd *dd = dev_get_drvdata(dev);
	struct dmof_worker *worker;
	int ret, cpu;
	bool val;

	ret = kstrtobool(buf, &val);
	if (ret < 0)
		return ret;

	cpus_read_lock();
	mutex_lock(&dd->lock);
	if (val == dd->val && !dd->retry)
		goto out;

	for_each_possible_cpu(cpu) {
		worker = &dd->workers[cpu];
		if (!worker->online)
			continue;

		worker->previous = worker->known ? worker->curr_val : dd->val;
		ret = dmof_request(worker, true, val);
		if (ret < 0)
			goto rollback;
	}
	dd->val = val;
	dd->retry = false;
	goto out;

rollback:
	/* Preserve the first error and undo only completed writes, in reverse. */
	dd->retry = true;
	while (cpu > 0) {
		worker = &dd->workers[--cpu];
		if (!worker->online)
			continue;
		if (dmof_request(worker, true, worker->previous))
			dev_err(dev, "DMOF rollback failed on CPU %d\n", cpu);
	}
out:
	mutex_unlock(&dd->lock);
	cpus_read_unlock();

	if (ret < 0)
		return ret;
	return count;
}

static ssize_t disable_memcpy_optimization_show(struct device *dev,
		struct device_attribute *attr, char *buf)
{
	struct qcom_dmof_dd *dd = dev_get_drvdata(dev);
	struct dmof_worker *worker;
	int cpu, ret = 0;
	u32 val = 1;

	cpus_read_lock();
	mutex_lock(&dd->lock);
	for_each_possible_cpu(cpu) {
		worker = &dd->workers[cpu];
		if (!worker->online)
			continue;
		ret = dmof_request(worker, false, 0);
		if (ret < 0)
			goto out;
		val &= worker->curr_val;
	}
	dd->val = val;
out:
	mutex_unlock(&dd->lock);
	cpus_read_unlock();

	if (ret < 0)
		return ret;
	return sysfs_emit(buf, "%u\n", val);
}

static DEVICE_ATTR_RW(disable_memcpy_optimization);

static void dmof_destroy_workers(struct qcom_dmof_dd *dd)
{
	unsigned int cpu;

	for_each_possible_cpu(cpu) {
		struct dmof_worker *worker = &dd->workers[cpu];

		if (worker->task)
			kthread_stop(worker->task);
		if (worker->ws)
			wakeup_source_unregister(worker->ws);
	}
}

static int dmof_create_worker(struct qcom_dmof_dd *dd, unsigned int cpu)
{
	struct sched_param param = { .sched_priority = MAX_RT_PRIO - 1 };
	struct dmof_worker *worker = &dd->workers[cpu];
	struct task_struct *task;
	int ret;

	worker->dd = dd;
	worker->cpu = cpu;
	init_waitqueue_head(&worker->waitq);
	init_completion(&worker->done);
	worker->ws = wakeup_source_register(NULL, "dmof_ws");
	if (!worker->ws)
		return -ENOMEM;

	task = kthread_create_on_cpu(qcom_dmof_kthread_fn, worker, cpu, "cpudmof/%u");
	if (IS_ERR(task))
		return PTR_ERR(task);
	worker->task = task;
	kthread_set_per_cpu(task, cpu);
	ret = kthread_park(task);
	if (ret)
		return ret;
	ret = sched_setscheduler_nocheck(task, SCHED_FIFO, &param);
	if (ret)
		return ret;

	worker->online = cpu_online(cpu);
	if (worker->online)
		kthread_unpark(task);
	return 0;
}

static int cpu_down_notifier(unsigned int cpu)
{
	struct dmof_worker *worker = &dmof_owner->workers[cpu];
	int ret;

	ret = kthread_park(worker->task);
	if (!ret)
		worker->online = false;
	return ret;
}

static int cpu_up_notifier(unsigned int cpu)
{
	struct qcom_dmof_dd *dd = dmof_owner;
	struct dmof_worker *worker = &dd->workers[cpu];

	/* Unparking a per-CPU kthread restores its CPU binding. */
	kthread_unpark(worker->task);
	worker->online = true;
	if (worker->curr_val != dd->val && dmof_request(worker, true, dd->val)) {
		dev_err(dd->dev, "Failed to restore DMOF on CPU %u\n", cpu);
		dd->retry = true;
	}
	return 0;
}

/* Called with the owner mutex and CPU hotplug read lock held. */
static void dmof_release(struct qcom_dmof_dd *dd)
{
	if (dd->hp_state > 0)
		cpuhp_remove_state_nocalls_cpuslocked(dd->hp_state);
	dmof_owner = NULL;
	dmof_destroy_workers(dd);
	cpus_read_unlock();

	dd->scmi->handle->devm_protocol_put(dd->scmi, QCOM_SCMI_VENDOR_PROTOCOL);
	dev_set_drvdata(dd->dev, NULL);
}

static int qcom_dmof_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct scmi_device *scmi;
	struct device_link *link;
	struct qcom_dmof_dd *dd;
	unsigned int cpu;
	int ret;

	dd = devm_kzalloc(dev, sizeof(*dd), GFP_KERNEL);
	if (!dd)
		return -ENOMEM;
	dd->workers = devm_kcalloc(dev, nr_cpu_ids, sizeof(*dd->workers), GFP_KERNEL);
	if (!dd->workers)
		return -ENOMEM;

	scmi = get_qcom_scmi_device();
	if (IS_ERR(scmi))
		return dev_err_probe(dev, PTR_ERR(scmi), "unable to get scmi_dev\n");

	mutex_lock(&dmof_owner_lock);
	if (dmof_owner) {
		ret = -EBUSY;
		goto unlock;
	}

	/* Keep the SCMI supplier bound until workers have stopped. */
	link = device_link_add(dev, &scmi->dev, DL_FLAG_AUTOREMOVE_CONSUMER);
	if (!link || READ_ONCE(link->status) != DL_STATE_CONSUMER_PROBE) {
		ret = -EPROBE_DEFER;
		goto unlock;
	}

	dd->ops = scmi->handle->devm_protocol_get(scmi, QCOM_SCMI_VENDOR_PROTOCOL, &dd->ph);
	if (IS_ERR(dd->ops)) {
		ret = PTR_ERR(dd->ops);
		goto unlock;
	}

	mutex_init(&dd->lock);
	dd->dev = dev;
	dd->scmi = scmi;
	dd->val = 1;
	dev_set_drvdata(dev, dd);
	cpus_read_lock();
	for_each_possible_cpu(cpu) {
		ret = dmof_create_worker(dd, cpu);
		if (ret)
			goto release;
	}

	dmof_owner = dd;
	ret = cpuhp_setup_state_nocalls_cpuslocked(CPUHP_AP_ONLINE_DYN, "dmof_cpu_hotplug",
						  cpu_up_notifier, cpu_down_notifier);
	if (ret < 0)
		goto release;
	dd->hp_state = ret;
	cpus_read_unlock();

	ret = device_create_file(dev, &dev_attr_disable_memcpy_optimization);
	if (!ret)
		goto unlock;
	cpus_read_lock();
release:
	dmof_release(dd);
unlock:
	mutex_unlock(&dmof_owner_lock);
	return ret;
}

static void qcom_dmof_remove(struct platform_device *pdev)
{
	device_remove_file(&pdev->dev, &dev_attr_disable_memcpy_optimization);
	mutex_lock(&dmof_owner_lock);
	cpus_read_lock();
	dmof_release(dev_get_drvdata(&pdev->dev));
	mutex_unlock(&dmof_owner_lock);
}

static const struct of_device_id qcom_dmof_match[] = {
	{ .compatible = "qcom,dmof" },
	{}
};

static struct platform_driver qcom_dmof_driver = {
	.probe = qcom_dmof_probe,
	.remove_new = qcom_dmof_remove,
	.driver = {
		.name = "qcom-dmof",
		.of_match_table = qcom_dmof_match,
	},
};

module_platform_driver(qcom_dmof_driver);

MODULE_SOFTDEP("pre: qcom_scmi_client");
MODULE_DESCRIPTION("QTI DMOF SCMI driver");
MODULE_LICENSE("GPL");
