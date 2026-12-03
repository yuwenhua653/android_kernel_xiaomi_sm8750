/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint32_t u32;
struct drm_panel { int id; };
#define pr_debug(...) ((void)0)
#define DEFINE_STATIC_SRCU(name) static test_lock name = TEST_LOCK_INIT
static test_event entered, release, draining, finished;
static int srcu_read_lock(test_lock *lock)
{
	lock_read(lock);
	return 1;
}
static void srcu_read_unlock(test_lock *lock, int index)
{
	assert(index == 1);
	unlock_read(lock);
}
static void synchronize_srcu(test_lock *lock)
{
	event_set(&draining);
	lock_write(lock);
	unlock_write(lock);
}
/* PRODUCTION */
static struct drm_panel panel;
static struct panel_event_notification notice;
static int calls, thermal_calls;
static void thermal_handler(enum panel_event_notifier_tag tag,
			    struct panel_event_notification *event, void *owner)
{
	assert(tag == PANEL_EVENT_NOTIFICATION_PRIMARY);
	assert(event == &notice && owner == &thermal_calls);
	thermal_calls++;
}
static void handler(enum panel_event_notifier_tag tag,
		struct panel_event_notification *event, void *owner)
{
	assert(tag == PANEL_EVENT_NOTIFICATION_PRIMARY);
	assert(event == &notice && owner == &calls);
	calls++;
	event_set(&entered);
	event_wait(&release);
}
static void deliver(void *unused)
{
	(void)unused;
	panel_event_notification_trigger(PANEL_EVENT_NOTIFICATION_PRIMARY, &notice);
}
static void detach(void *cookie)
{
	panel_event_notifier_unregister_sync(cookie);
	event_set(&finished);
}
int main(void)
{
	test_thread reader, remover;
	void *cookie, *thermal;

	event_init(&entered);
	event_init(&release);
	event_init(&draining);
	event_init(&finished);
	notice.panel = &panel;
	assert(PANEL_EVENT_NOTIFIER_ANNIBALE_THERMAL == 6);
	assert(IS_ERR(panel_event_notifier_register(PANEL_EVENT_NOTIFICATION_PRIMARY,
		PANEL_EVENT_NOTIFIER_CLIENT_MAX, &panel, thermal_handler, &thermal_calls)));
	thermal = panel_event_notifier_register(PANEL_EVENT_NOTIFICATION_PRIMARY,
		PANEL_EVENT_NOTIFIER_ANNIBALE_THERMAL, &panel, thermal_handler, &thermal_calls);
#ifdef CONFIG_MI_THERMAL_INTERFACE_MODULE
	assert(!IS_ERR_OR_NULL(thermal));
#else
	assert(IS_ERR(thermal));
#endif
	cookie = panel_event_notifier_register(PANEL_EVENT_NOTIFICATION_PRIMARY,
			PANEL_EVENT_NOTIFIER_CLIENT_BATTERY_CHARGER, &panel, handler, &calls);
	assert(!IS_ERR_OR_NULL(cookie));
	panel_event_notification_trigger(PANEL_EVENT_NOTIFICATION_PRIMARY, NULL);
	panel_event_notification_trigger(PANEL_EVENT_NOTIFICATION_SECONDARY, &notice);
	assert(!calls);
	thread_create(&reader, deliver, NULL);
	event_wait(&entered);
	thread_create(&remover, detach, cookie);
	event_wait(&draining);
	assert(!event_ready(&finished));
	event_set(&release);
	thread_join(reader);
	thread_join(remover);
	deliver(NULL);
	assert(calls == 1 && event_ready(&finished));
#ifdef CONFIG_MI_THERMAL_INTERFACE_MODULE
	assert(thermal_calls == 2);
	panel_event_notifier_unregister_sync(thermal);
	deliver(NULL);
	assert(thermal_calls == 2);
#else
	assert(!thermal_calls);
#endif
	event_destroy(&entered);
	event_destroy(&release);
	event_destroy(&draining);
	event_destroy(&finished);
	return 0;
}
