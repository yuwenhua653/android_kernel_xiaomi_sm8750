// SPDX-License-Identifier: GPL-2.0-only
/* Run the actual driver against a sparse CPU set and a fake SCMI supplier. */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <semaphore.h>
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef uint32_t u32;
#define nr_cpu_ids 7
#define for_each_possible_cpu(i) for ((i) = 0; (i) < nr_cpu_ids; (i) += 2)
#define cpu_online(i) ((i) != 2)
#define EPROBE_DEFER 517
#define MAX_RT_PRIO 100
#define GFP_KERNEL 0
#define QCOM_SCMI_VENDOR_PROTOCOL 0x80
#define DL_FLAG_AUTOREMOVE_CONSUMER 1
#define DL_STATE_CONSUMER_PROBE 2
#define READ_ONCE(v) (v)
struct device_link { int status; };
#define CPUHP_AP_ONLINE_DYN 11
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define ERR_PTR(i) ((void *)(intptr_t)(i))
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define dev_err_probe(dev,err,...) (err)
#define dev_err(...) ((void)0)
#define sysfs_emit(b,fmt,v) snprintf(b, 16, fmt, v)
#define cpu_to_le32(v) (v)
#define le32_to_cpu(v) (v)
#define WRITE_ONCE(v,n) __atomic_store_n(&(v), n, __ATOMIC_RELAXED)
#define smp_store_release(p,v) __atomic_store_n(p, v, __ATOMIC_RELEASE)
#define smp_load_acquire(p) __atomic_load_n(p, __ATOMIC_ACQUIRE)
#define CHECK(call) assert((call) == 0)
struct mutex { int held; };
#define DEFINE_MUTEX(m) struct mutex m
#define mutex_init(m) ((m)->held = 0)
#define mutex_lock(m) assert(!(m)->held++)
#define mutex_unlock(m) assert(1 == (m)->held--)
static int readers;
#define cpus_read_lock() assert(!readers++)
#define cpus_read_unlock() assert(1 == readers--)
struct device { void *data, *allocs[2]; int n; };
struct platform_device { struct device dev; };
struct device_attribute { int id; };
#define DEVICE_ATTR_RW(name) struct device_attribute dev_attr_##name
#define dev_set_drvdata(d,v) ((d)->data = (v))
#define dev_get_drvdata(d) ((d)->data)
struct wakeup_source { bool held; };
struct scmi_protocol_handle { int id; };
struct qcom_scmi_vendor_ops {
	int (*set_param)(struct scmi_protocol_handle *, void *, u32, u32, size_t);
	int (*get_param)(struct scmi_protocol_handle *, void *, u32, u32, size_t, size_t);
};
struct scmi_device;
struct scmi_handle {
	const struct qcom_scmi_vendor_ops *(*devm_protocol_get)(struct scmi_device *,
			int, struct scmi_protocol_handle **);
	void (*devm_protocol_put)(struct scmi_device *, int);
};
struct scmi_device { struct device dev; struct scmi_handle *handle; };

static int fail_at, step, workers, sources, hp, files, protocols;
static bool fail(void) { return ++step == fail_at; }
static int kstrtobool(const char *buf, bool *out)
{
	if (*buf != '0' && *buf != '1')
		return -EINVAL;
	*out = *buf == '1';
	return 0;
}
static void *alloc_zero(struct device *dev, size_t bytes)
{
	if (fail())
		return NULL;
	assert(dev->n < 2);
	return dev->allocs[dev->n++] = calloc(1, bytes);
}
#define devm_kzalloc(d,s,g) alloc_zero(d,s)
#define devm_kcalloc(d,n,s,g) alloc_zero(d,(n)*(s))
static void free_devres(struct device *dev)
{
	assert(!dev->data);
	while (dev->n)
		free(dev->allocs[--dev->n]);
}
static struct scmi_device supplier;
#define get_qcom_scmi_device() (fail() ? ERR_PTR(-EPROBE_DEFER) : &supplier)
static struct device_link *device_link_add(struct device *dev, struct device *s, int flags)
{
	static struct device_link link;

	assert(s == &supplier.dev && flags == DL_FLAG_AUTOREMOVE_CONSUMER);
	if (fail())
		return NULL;
	link.status = fail() ? 0 : DL_STATE_CONSUMER_PROBE;
	return &link;
}
static struct wakeup_source *wakeup_source_register(void *dev, const char *name)
{
	if (fail())
		return NULL;
	sources++;
	return calloc(1, sizeof(struct wakeup_source));
}
static void wakeup_source_unregister(struct wakeup_source *ws)
{
	assert(!ws->held && sources-- > 0);
	free(ws);
}
static void __pm_stay_awake(struct wakeup_source *ws)
{
	assert(!ws->held);
	ws->held = true;
}
static void __pm_relax(struct wakeup_source *ws)
{
	assert(ws->held);
	ws->held = false;
}
static int cpuhp_setup_state_nocalls_cpuslocked(int state, const char *name,
					       int (*up)(unsigned), int (*down)(unsigned))
{
	assert(!hp && workers == 4 && readers);
	return fail() ? -ENOSPC : (hp = state + 1);
}
static void cpuhp_remove_state_nocalls_cpuslocked(int state)
{
	assert(state == hp && readers && !files);
	hp = 0;
}
static int device_create_file(struct device *dev, struct device_attribute *attr)
{
	assert(hp && !readers && !files && dev->data);
	if (fail())
		return -EIO;
	files++;
	return 0;
}
static void device_remove_file(struct device *dev, struct device_attribute *attr)
{
	assert(hp && !readers && files-- == 1);
}

typedef struct { pthread_mutex_t lock; pthread_cond_t cv; } wait_queue_head_t;
#define init_waitqueue_head(q) do { CHECK(pthread_mutex_init(&(q)->lock, NULL)); \
	CHECK(pthread_cond_init(&(q)->cv, NULL)); } while (0)
#define wait_event(q,cond) do { CHECK(pthread_mutex_lock(&(q).lock)); \
	while (!(cond)) { CHECK(pthread_cond_wait(&(q).cv, &(q).lock)); } \
	CHECK(pthread_mutex_unlock(&(q).lock)); } while (0)
static void wake_up(wait_queue_head_t *q)
{
	CHECK(pthread_mutex_lock(&q->lock));
	CHECK(pthread_cond_broadcast(&q->cv));
	CHECK(pthread_mutex_unlock(&q->lock));
}
struct completion { sem_t sem; };
#define init_completion(c) CHECK(sem_init(&(c)->sem, 0, 0))
#define reinit_completion(c) ((void)0)
#define complete(c) CHECK(sem_post(&(c)->sem))
#define wait_for_completion(c) CHECK(sem_wait(&(c)->sem))
struct task_struct {
	pthread_t thread;
	wait_queue_head_t *q;
	void *data;
	int (*run)(void *);
	unsigned cpu;
	atomic_bool park, stop;
	sem_t parked;
};
static _Thread_local struct task_struct *self;
static int map_error = -1;
#define get_cpu() self->cpu
#define put_cpu() ((void)0)
#define cpu_logical_to_phys(c) ((int)(c) == map_error ? -EPROBE_DEFER : (int)(c) + 16)
#define kthread_should_stop() atomic_load(&self->stop)
#define kthread_should_park() atomic_load(&self->park)
#define kthread_set_per_cpu(t,c) assert((t)->cpu == (c))
static struct task_struct *kthread_create_on_cpu(int (*fn)(void *), void *data,
						  unsigned cpu, const char *name);
static int kthread_park(struct task_struct *task)
{
	if (fail())
		return -EBUSY;
	assert(!atomic_exchange(&task->park, true));
	wake_up(task->q);
	CHECK(sem_wait(&task->parked));
	return 0;
}
static void kthread_parkme(void)
{
	CHECK(sem_post(&self->parked));
	wait_event(*self->q, !kthread_should_park() || kthread_should_stop());
}
static void kthread_unpark(struct task_struct *task)
{
	assert(atomic_exchange(&task->park, false));
	wake_up(task->q);
}
static void kthread_stop(struct task_struct *task)
{
	assert(!hp && !files && workers-- > 0);
	atomic_store(&task->stop, true);
	wake_up(task->q);
	CHECK(pthread_join(task->thread, NULL));
	CHECK(sem_destroy(&task->parked));
	free(task);
}
static int sched_setscheduler_nocheck(struct task_struct *task, int policy,
				      struct sched_param *param)
{
	assert(task->park && policy == SCHED_FIFO && param->sched_priority == MAX_RT_PRIO - 1);
	return fail() ? -EPERM : 0;
}

/* DRIVER */

static void *start(void *data)
{
	self = data;
	assert(self->run(self->data) == 0);
	return NULL;
}
static struct task_struct *kthread_create_on_cpu(int (*fn)(void *), void *data,
						  unsigned cpu, const char *name)
{
	struct task_struct *task;

	if (fail())
		return ERR_PTR(-ENOMEM);
	task = calloc(1, sizeof(*task));
	workers++;
	task->cpu = cpu;
	task->q = &((struct dmof_worker *)data)->waitq;
	task->data = data;
	task->run = fn;
	CHECK(sem_init(&task->parked, 0, 0));
	CHECK(pthread_create(&task->thread, NULL, start, task));
	return task;
}

static unsigned values[nr_cpu_ids], order[64], nset;
static int fail_get = -1, fail_set, fail_undo;
static struct scmi_protocol_handle protocol;
static int write_value(struct scmi_protocol_handle *ph, void *buf, u32 algo, u32 id, size_t n)
{
	u32 *v = buf;

	assert(protocols && ph == &protocol && algo == DMOF_ALGO_STR && id == 1);
	assert(v[0] == self->cpu + 16 && v[1] <= 1 && n == 8);
	assert(nset < 64);
	order[nset++] = self->cpu;
	if ((int)nset == fail_set)
		return -EREMOTEIO;
	if ((int)nset == fail_undo)
		return -EIO;
	values[self->cpu] = v[1];
	return 0;
}
static int read_value(struct scmi_protocol_handle *ph, void *buf, u32 algo, u32 id,
		      size_t in, size_t out)
{
	u32 *v = buf;

	assert(protocols && ph == &protocol && algo == DMOF_ALGO_STR && id == 1);
	assert(*v == self->cpu + 16 && in == 4 && out == 4);
	if ((int)self->cpu == fail_get)
		return -EIO;
	*v = values[self->cpu];
	return 0;
}
static const struct qcom_scmi_vendor_ops *get_ops(struct scmi_device *dev, int id,
						  struct scmi_protocol_handle **ph)
{
	static const struct qcom_scmi_vendor_ops ops = { write_value, read_value };

	if (fail())
		return ERR_PTR(-ENODEV);
	assert(dev == &supplier && id == QCOM_SCMI_VENDOR_PROTOCOL && !protocols++);
	*ph = &protocol;
	return &ops;
}
static void put_ops(struct scmi_device *dev, int id)
{
	assert(dev == &supplier && id == QCOM_SCMI_VENDOR_PROTOCOL && protocols-- == 1);
	assert(!sources && !workers && !hp && !readers);
}
static struct scmi_handle handle = { get_ops, put_ops };
static void clean(struct platform_device *pdev)
{
	assert(!workers && !hp && !sources && !protocols && !files && !readers);
	assert(!dmof_owner && !dmof_owner_lock.held);
	free_devres(&pdev->dev);
}
int main(void)
{
	struct platform_device pdev = {0}, extra = {0};
	struct device *dev = &pdev.dev;
	char buf[16];

	supplier.handle = &handle;
	for (fail_at = 1; fail_at <= 24; ++fail_at) {
		step = 0;
		assert(qcom_dmof_probe(&pdev) < 0);
		clean(&pdev);
	}
	step = fail_at = 0;
	assert(!qcom_dmof_probe(&pdev) && step == 24 && !nset);
	assert(qcom_dmof_probe(&extra) == -EBUSY);
	free_devres(&extra.dev);
	assert(hp && files && workers == 4 && sources == 4);

#define STORE(v) disable_memcpy_optimization_store(dev, NULL, v, 1)
#define SHOW() disable_memcpy_optimization_show(dev, NULL, buf)
	for (int i = 0; i < nr_cpu_ids; ++i)
		values[i] = 1;
	assert(STORE("x") == -EINVAL && STORE("1") == 1 && !nset);
	fail_get = 4;
	assert(SHOW() == -EIO);
	fail_get = -1;
	assert(SHOW() == 2 && !strcmp(buf, "1\n"));
	fail_set = 3;
	assert(STORE("0") == -EREMOTEIO && nset == 5);
	assert(!memcmp(order, (unsigned[]){0,4,6,4,0}, nset * sizeof(unsigned)));
	assert(values[0] && values[4] && values[6]);
	nset = 0;
	fail_undo = 4;
	assert(STORE("0") == -EREMOTEIO && nset == 5);
	assert(values[0] && !values[4] && values[6]);
	fail_set = fail_undo = 0;
	assert(STORE("1") == 1 && values[4]);
	assert(STORE("0") == 1 && !values[0] && !values[4] && !values[6]);
	assert(SHOW() == 2 && !strcmp(buf, "0\n"));
	assert(!cpu_down_notifier(4));
	assert(STORE("1") == 1 && !values[4]);
	assert(!cpu_up_notifier(4) && values[4]);
	assert(!cpu_up_notifier(2) && values[2]);
	map_error = 6;
	assert(SHOW() == -EPROBE_DEFER);
	map_error = -1;
	for (int n = 0; n < 100; ++n) {
		nset = 0;
		assert(STORE(n & 1 ? "1" : "0") == 1 && nset == 4);
		assert(SHOW() == 2 && buf[0] == '0' + (n & 1));
	}
	assert(!cpu_down_notifier(6));
	qcom_dmof_remove(&pdev);
	clean(&pdev);
	assert(!qcom_dmof_probe(&pdev));
	qcom_dmof_remove(&pdev);
	clean(&pdev);
	puts("DMOF: 24 probe faults, sparse CPUs, rollback, hotplug, retry and teardown passed");
	return 0;
}
