/* SPDX-License-Identifier: GPL-2.0-only */
enum { WAKE, SHIP, SHUTDOWN, BC12, QC, BUCK, GLINK, NR_RESOURCES };
static unsigned int owned, cancelled;
static int failed = -1, queues;
static int acquire(int id)
{
	assert(!(owned & (1U << id)));
	if (failed == id)
		return -EIO;
	owned |= 1U << id;
	return 0;
}
static int release(int id)
{
	assert(owned & (1U << id));
	owned &= ~(1U << id);
	return 0;
}
struct device { void *of_node; };
struct platform_device { struct device dev; void *data; };
struct notifier_block { int notifier_call, priority; };
struct delayed_work { int id; };
struct qcom_subpmic {
	struct device *dev;
	struct notifier_block ship_mode_nb, shutdown_nb;
	struct delayed_work update_usb_type_work, sync_cfg_work, notify_change_work;
	int notify_lock, notify_list;
	bool stopping;
};
struct qcom_subpmic_notify_entry { int node; };
static struct qcom_subpmic storage;
#define devm_kzalloc(dev, n, gfp) (memset(&storage, 0, n), &storage)
#define EPROBE_DEFER 517
#define mca_log_info(...) ((void)0)
#define mca_get_hwid_info() 1
#define qcom_subpmic_parse_dt(sc, node) ((void)(sc))
#define INIT_LIST_HEAD(p) ((void)(p))
#define spin_lock_init(p) (*(p) = 0)
#define spin_lock(p) do { assert(!*(p)); ++*(p); } while (0)
#define spin_unlock(p) do { assert(*(p) == 1); --*(p); } while (0)
#define INIT_DELAYED_WORK(w, fn) ((void)(w))
#define INIT_WORK(w, fn) ((void)(w))
#define device_set_wakeup_capable(d, v) ((void)(d))
#define device_init_wakeup(d, v) ((v) ? acquire(WAKE) : release(WAKE))
#define platform_set_drvdata(p, v) ((p)->data = (v))
#define platform_get_drvdata(p) ((p)->data)
#define qcom_subpmic_ship_mode SHIP
#define qcom_subpmic_shutdown_cb SHUTDOWN
#define register_reboot_notifier(n) acquire((n)->notifier_call)
#define unregister_reboot_notifier(n) release((n)->notifier_call)
#define platform_bc12_class_ops_register(id, ops, data) acquire(BC12)
#define protocol_class_qc_register_ops(id, ops, data) acquire(QC)
#define platform_class_buckchg_ops_register(id, data, ops) acquire(BUCK)
#define mca_adsp_glink_resister_ops(ops, data) acquire(GLINK)
#define platform_bc12_class_ops_unregister(id, ops, data) release(BC12)
#define protocol_class_qc_unregister_ops(id, ops, data) release(QC)
#define platform_class_buckchg_ops_unregister(id, data, ops) release(BUCK)
#define mca_adsp_glink_unregister_ops(ops, data) release(GLINK)
#define msecs_to_jiffies(n) (n)
#define queue_delayed_work(wq, work, delay) ((void)(work), (void)(delay), ++queues)
#define cancel_delayed_work_sync(w) do { cancelled |= 1U << (w)->id; } while (0)
#define cancel_work_sync(w) cancel_delayed_work_sync(w)
#define list_for_each_entry_safe(e, n, h, m) for ((e) = NULL, (n) = NULL; (e); (e) = (n))
#define list_del(n) ((void)(n))
#define kfree free
/* PRODUCTION */
int main(void)
{
	struct platform_device device = { 0 };
	for (failed = 0; failed < NR_RESOURCES; ++failed) {
		assert(qcom_subpmic_probe(&device) == -EIO);
		assert(!owned && !queues);
	}
	assert(!qcom_subpmic_probe(&device));
	assert(owned == (1U << NR_RESOURCES) - 1 && queues == 2);
	storage.update_usb_type_work.id = 0;
	storage.sync_cfg_work.id = 1;
	storage.notify_change_work.id = 2;
	assert(!qcom_subpmic_remove(&device));
	assert(!owned && cancelled == 7);
	qcom_subpmic_queue_delayed(&storage, &storage.sync_cfg_work, 25);
	assert(queues == 2);
	return 0;
}
