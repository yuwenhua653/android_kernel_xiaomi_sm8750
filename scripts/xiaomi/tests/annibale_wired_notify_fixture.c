/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
typedef uint32_t u32;
typedef int32_t s32;
typedef u32 __le32;
#define le32_to_cpu(x) (x)
#define MCA_GLINK_DATA_MAX 256
#ifndef EPROTO
#define EPROTO 71
#endif
/* PROTOCOL */
struct work_struct { int id; };
struct mca_glink {
	bool up, ready;
	int queued_events, ack;
	struct mca_pending pending;
};
struct mca_channel { struct mca_glink *glink; u32 owner; };
/* EVENT */
static struct mca_event *queued;
#define MCA_MAX_EVENTS 64
#define atomic_read(n) (*(n))
#define atomic_inc(n) (++*(n))
#define kzalloc(n, flags) calloc(1, n)
#define INIT_WORK(w, fn) ((void)(w))
#define queue_work(q,w) (queued = (struct mca_event *)(w))
#define complete(p) (++*(p))
#define dev_warn_ratelimited(...) ((void)0)
#define spin_lock_irqsave(lock, flags) ((flags) = 0)
#define spin_unlock_irqrestore(lock, flags) ((void)(flags))
enum { PMIC_GLINK_STATE_DOWN, PMIC_GLINK_STATE_UP };
struct callbacks {
	void (*glink_state_down)(void *);
	void (*glink_state_up)(void *);
	void (*notification)(u32, void *, u32, void *);
};
#define glink_down_cb glink_state_down
#define sync_data_cb glink_state_up
#define notify_cb notification
struct mca_listener { struct callbacks cb; void *data; };
struct list_head { struct mca_listener *first; };
#define list_for_each_entry(it, head, field) for ((it) = (head)->first; (it); (it) = NULL)
/* TRANSPORT */
enum {
	SUBPMIC_NOTIFY_USB_TYPE, SUBPMIC_NOTIFY_CHARGE_TYPE, SUBPMIC_NOTIFY_ENABLE_BOOST,
	SUBPMIC_NOTIFY_PLATE_SHOCK, SUBPMIC_NOTIFY_LPD_STATUS, SUBPMIC_NOTIFY_CC_SHORT_VBUS,
	SUBPMIC_NOTIFY_PPS_PTF, SUBPMIC_NOTIFY_SINK_PWR_SUSPEND, SUBPMIC_NOTIFY_CP_REVERT,
	SUBPMIC_NOTIFY_OTG_CP_CONFIG, SUBPMIC_NOTIFY_SBU_LPD
};
struct qcom_subpmic {
	int lpd_status, cc_short_vbus, pps_ptf, eu_model, cp_vbus_revert, sbu_lpd;
	u8 sink_pwr_suspend;
};
static int wakeups, entries, queued_val;
#define qcom_subpmic_queue_delayed(...) ((void)0)
#define qcom_subpmic_queue_notify(sc, type, v) do { ++entries; queued_val = (v); } while (0)
#define pm_wakeup_dev_event(...) ((void)++wakeups)
#define mca_log_err(...) ((void)0)
#define mca_log_info(...) ((void)0)
#define qcom_subpmic_report_uevent(...) ((void)0)
#define mca_event_block_notify(...) ((void)0)
#define mca_strategy_func_process(...) ((void)0)
#define platform_class_cp_set_revchg(...) ((void)0)
/* SUBPMIC */
static u32 received;
static void receive(u32 prop, void *data, u32 len, void *priv)
{
	received = len;
	qcom_subpmic_notify_cb(prop, data, len, priv);
}
int main(void)
{
	struct mca_glink gd = { .up = true, .ready = true };
	struct mca_channel channel = { &gd, MCA_OWNER };
	struct qcom_subpmic sc = { 0 };
	struct mca_listener listener = { .cb.notification = receive, .data = &sc };
	struct list_head list = { &listener };
	struct mca_notification msg = { .hdr = { MCA_OWNER, MCA_NOTIFY, 0 } };
	const size_t prefix = offsetof(struct mca_notification, data);
	u32 value = 128;
	memcpy(msg.data, &value, sizeof(value));
	for (u32 n = 0; n <= sizeof(msg.data); ++n) {
		msg.notification = SUBPMIC_NOTIFY_ENABLE_BOOST;
		entries = wakeups = 0;
		assert(!mca_rx(&channel, &msg, prefix + n) && queued && gd.queued_events == 1);
		mca_dispatch(&list, queued);
		assert(received == n && entries == (n >= 4) && wakeups == entries);
		if (entries)
			assert(queued_val == (int)value);
		free(queued);
		queued = NULL;
		gd.queued_events--;
	}
	assert(mca_rx(&channel, &msg, prefix - 1) == -EINVAL && !queued);
	assert(mca_rx(&channel, &msg, sizeof(msg) + 1) == -EINVAL && !queued);
	entries = wakeups = 0;
	qcom_subpmic_notify_cb(SUBPMIC_NOTIFY_USB_TYPE, NULL, 0, &sc);
	qcom_subpmic_notify_cb(SUBPMIC_NOTIFY_CHARGE_TYPE, NULL, 0, &sc);
	qcom_subpmic_notify_cb(SUBPMIC_NOTIFY_PLATE_SHOCK, NULL, 0, &sc);
	assert(wakeups == 3 && entries == 2 && !queued_val);
	return 0;
}
