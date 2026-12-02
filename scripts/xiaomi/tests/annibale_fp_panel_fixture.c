/* SPDX-License-Identifier: GPL-2.0-only */
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <assert.h>
#include <errno.h>

#define IS_ENABLED(x) 1
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x,v) ((x) = (v))
#define EPROBE_DEFER 517
#define PTR_ERR(p) ((long)(intptr_t)(p))
#define ERR_PTR(e) ((void *)(intptr_t)(e))
#define IS_ERR_OR_NULL(p) (!(p) || (uintptr_t)(p) >= (uintptr_t)-4095)
#define container_of(p,t,m) ((t *)((char *)(p) - offsetof(t,m)))
#define pr_err(...) ((void)0)
#define pr_warn_ratelimited(...) ((void)0)
#define HZ 100
enum panel_event_notifier_client { PANEL_EVENT_NOTIFIER_CLIENT_FINGERPRINT,
                                  PANEL_EVENT_NOTIFIER_CLIENT_FINGERPRINT_SECOND };
enum panel_event_notifier_tag { PANEL_EVENT_NOTIFICATION_PRIMARY, PANEL_EVENT_NOTIFICATION_SECONDARY };
enum { DRM_PANEL_EVENT_UNBLANK, DRM_PANEL_EVENT_BLANK, FP_NETLINK_SCREEN_ON, FP_NETLINK_SCREEN_OFF };
struct panel_event_notification { int notif_type; struct { bool early_trigger; } notif_data; };
struct device_node { int id; };
struct drm_panel { int id; };
struct work_struct { int unused; };
struct delayed_work { struct work_struct work; };
struct fp_device {
    struct delayed_work screen_state_dw;
    void *panel_cookie, *secondary_panel_cookie;
    int fb_black, wait_finger_down, device_available, fp_netlink_enabled;
};
typedef void (*handler_t)(enum panel_event_notifier_tag, struct panel_event_notification *, void *);
static bool fp_ready;
static int system_power_efficient_wq, queued, cancelled, drained, refs, register_calls, delivered = -1;
static int first = -EPROBE_DEFER, second = -EPROBE_DEFER, registration_error;
static bool have_screen = true, has_secondary;
static struct device_node screen = {0}, children[] = {{1}, {2}};
static struct drm_panel display;
static char cookies[2];
static struct device_node *of_find_node_by_name(void *start, const char *name) {
    assert(!start && !strcmp(name, "fingerprint-screen"));
    if (!have_screen) return NULL;
    refs++;
    return &screen;
}
static int of_count_phandle_with_args(struct device_node *n, const char *p, const char *unused) {
    assert(n == &screen && !unused);
    return !strcmp(p, "panel") ? 2 : has_secondary ? 1 : -EINVAL;
}
static struct device_node *of_parse_phandle(struct device_node *n, const char *p, int i) {
    (void)p;
    assert(n == &screen && i >= 0 && i < 2);
    refs++;
    return &children[i];
}
static void of_node_put(struct device_node *n) { assert(n && refs); refs--; }
static struct drm_panel *of_drm_find_panel(struct device_node *n) {
    int rc = n->id == 1 ? first : second;
    return rc ? ERR_PTR(rc) : &display;
}
static void *panel_event_notifier_register(enum panel_event_notifier_tag t, enum panel_event_notifier_client c,
                                          struct drm_panel *p, handler_t f, void *d) {
    assert((int)t == (int)c && p == &display && f && d);
    register_calls++;
    return registration_error ? ERR_PTR(registration_error) : &cookies[t];
}
static void fp_netlink_send(struct fp_device *d, int event) { assert(d); delivered = event; }
static void queue_delayed_work(int q, struct delayed_work *w, int time) {
    assert(q == system_power_efficient_wq && w && time == 5 * HZ); queued++;
}
static void cancel_delayed_work_sync(struct delayed_work *w) { assert(w); cancelled++; }
static void panel_event_notifier_unregister_sync(void *cookie) {
    assert(cancelled && (cookie == &cookies[0] || cookie == &cookies[1])); drained++;
}
/* PRODUCTION */
int main(void) {
    struct fp_device d = {0};
    struct panel_event_notification n = { DRM_PANEL_EVENT_BLANK, { true } };
    fp_ready = true;
    for (int i = 0; i < 7; ++i) fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(queued == 7 && register_calls == 0 && !refs);
    second = 0;
    registration_error = -ENOMEM;
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(queued == 8 && !d.panel_cookie);
    registration_error = 0;
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(queued == 8 && d.panel_cookie == &cookies[0] && !refs);
    has_secondary = true; first = 0;
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(register_calls == 3 && d.secondary_panel_cookie == &cookies[1]);
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(register_calls == 3 && !refs);
    fp_screen_state_for_fingerprint_callback(PANEL_EVENT_NOTIFICATION_PRIMARY, &n, &d);
    assert(!d.fb_black && delivered == -1);
    n.notif_data.early_trigger = false;
    fp_screen_state_for_fingerprint_callback(PANEL_EVENT_NOTIFICATION_PRIMARY, &n, &d);
    assert(d.fb_black && d.wait_finger_down && delivered == -1);
    d.device_available = 1; d.fp_netlink_enabled = 1; n.notif_type = DRM_PANEL_EVENT_UNBLANK;
    fp_screen_state_for_fingerprint_callback(PANEL_EVENT_NOTIFICATION_PRIMARY, &n, &d);
    assert(!d.fb_black && delivered == FP_NETLINK_SCREEN_ON);
    fp_ready = false;
    fp_stop_panel_notifier(&d);
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    fp_stop_panel_notifier(&d);
    assert(drained == 2 && !d.panel_cookie && !d.secondary_panel_cookie && queued == 8 && !refs);
    fp_ready = true; have_screen = false;
    fp_register_panel_notifier_work(&d.screen_state_dw.work);
    assert(queued == 8 && !refs);
    return 0;
}
