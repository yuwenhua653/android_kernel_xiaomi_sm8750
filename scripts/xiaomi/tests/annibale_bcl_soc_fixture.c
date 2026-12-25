// SPDX-License-Identifier: GPL-2.0-only
/* The production driver and relevant thermal core functions are inserted below. */
typedef int64_t s64;
#define READ_ONCE(x) (x)
#define container_of(p,t,m) ((t *)((char *)(p) - offsetof(t, m)))
#define THERMAL_TEMP_INVALID (-274000)
#define NOTIFY_DONE 0
#define NOTIFY_OK 1
#define PSY_EVENT_PROP_CHANGED 0
#define POWER_SUPPLY_PROP_CAPACITY 1
#define EPROBE_DEFER 517
#define dev_err_probe(dev,err,...) (err)
#define dev_err(...) ((void)0)
#define dev_warn(...) ((void)0)
#define dev_dbg(...) ((void)0)
#define trace_thermal_temperature(tz) ((void)0)
#define thermal_genl_sampling_temp(id,t) ((void)0)
#define WARN_ONCE(cond,...) (cond)
#define lockdep_assert_held(p) assert(mutex_depth)
#define test_bit(n,p) ((*(p) >> (n)) & 1)
#define handle_critical_trips(tz,id,t,type) assert(0)
#define monitor_thermal_zone(tz) ((void)0)
#define thermal_notify_tz_trip_up(id,i,temp) (tz->up[i]++)
#define thermal_notify_tz_trip_down(id,i,temp) (tz->down[i]++)

struct device { void *ptr; };
struct platform_device { struct device dev; void *data; };
#define platform_get_drvdata(p) ((p)->data)
#define platform_set_drvdata(p,d) ((p)->data = (d))
static int fail_alloc, fail_tz, fail_notifier, notify_during_registration;
static int zone_count, notifier_count, disabled, cancelled, stop_pending;
static void *devm_kzalloc(struct device *dev, size_t size, int flags)
{
	assert(!dev->ptr);
	return dev->ptr = fail_alloc ? NULL : calloc(1, size);
}

struct work_struct { void (*fn)(struct work_struct *); int pending, running, cancelled; };
static test_event entered, resume_read, cancel_started;
static int block_read;
static test_thread running_thread;
static struct work_struct *running_work;
static struct work_struct *current_work(void) { return running_work; }
#define INIT_WORK(w,f) ((w)->fn = (f))
static void schedule_work(struct work_struct *w)
{
	assert(!w->cancelled && w->fn);
	w->pending = 1;
}
static void do_work(void *data)
{
	struct work_struct *w = data;

	assert(w->pending && !w->cancelled && !w->running);
	w->pending = 0;
	w->running = 1;
	running_work = w;
	w->fn(w);
	running_work = NULL;
	w->running = 0;
}
static void cancel_work_sync(struct work_struct *w)
{
	assert(!w->cancelled && stop_pending);
	stop_pending = 0;
	if (w->running) {
		event_set(&cancel_started);
		thread_join(running_thread);
	}
	assert(!w->running);
	w->pending = 0;
	w->cancelled = 1;
	cancelled++;
}

struct power_supply_desc { const char *name; };
struct power_supply { struct power_supply_desc *desc; int refs, gets, puts, cap, error; };
union power_supply_propval { int intval; };
static struct power_supply_desc battery_desc = { "battery" }, usb_desc = { "usb" };
static struct power_supply battery = { .desc = &battery_desc }, replacement = { .desc = &battery_desc };
static struct power_supply *provider;
static struct power_supply *power_supply_get_by_name(const char *name)
{
	assert(!strcmp(name, "battery"));
	if (provider) {
		provider->gets++;
		provider->refs++;
	}
	return provider;
}
static int power_supply_get_property(struct power_supply *p, int prop, union power_supply_propval *v)
{
	assert(p->refs == 1 && prop == POWER_SUPPLY_PROP_CAPACITY);
	if (block_read) {
		event_set(&entered);
		event_wait(&resume_read);
	}
	if (p->error)
		return p->error;
	v->intval = p->cap;
	return 0;
}
static void power_supply_put(struct power_supply *p)
{
	assert(p->refs == 1);
	p->refs--;
	p->puts++;
}

struct notifier_block {
	int (*notifier_call)(struct notifier_block *, unsigned long, void *);
	int registered;
};
static int power_supply_reg_notifier(struct notifier_block *nb)
{
	assert(zone_count && nb->notifier_call && !nb->registered);
	if (fail_notifier)
		return fail_notifier;
	notifier_count++;
	nb->registered = 1;
	if (notify_during_registration) {
		assert(nb->notifier_call(nb, PSY_EVENT_PROP_CHANGED, &battery) == NOTIFY_OK);
	}
	return 0;
}
static void power_supply_unreg_notifier(struct notifier_block *nb)
{
	assert(nb->registered && notifier_count > 0);
	nb->registered = 0;
	notifier_count--;
	stop_pending = 1;
}

enum thermal_notify_event { THERMAL_EVENT_UNSPECIFIED, THERMAL_EVENT_TEMP_SAMPLE };
enum thermal_trend { THERMAL_TREND_STABLE, THERMAL_TREND_RAISING, THERMAL_TREND_DROPPING };
enum { THERMAL_TRIP_PASSIVE, THERMAL_TRIP_CRITICAL, THERMAL_TRIP_HOT };
struct thermal_trip { int temperature, hysteresis, type; };
struct thermal_zone_device;
struct thermal_zone_device_ops {
	int (*get_temp)(struct thermal_zone_device *, int *);
	int (*get_trend)(struct thermal_zone_device *, const struct thermal_trip *, enum thermal_trend *);
	int (*set_trip_hyst)(struct thermal_zone_device *, int, int);
	int (*set_trips)(struct thermal_zone_device *, int, int);
	int (*change_mode)(struct thermal_zone_device *, int);
};
struct thermal_zone_device {
	test_lock lock;
	int temperature, last_temperature, num_trips, trips_disabled;
	int prev_low_trip, prev_high_trip, id, notify_event, suspended;
	int active, enabled, present, mapped, up[3], down[3];
	struct thermal_trip *trips, trip_store[3];
	const struct thermal_zone_device_ops *ops;
	void *priv;
};
static int with_map;
static int qti_tz_change_mode(struct thermal_zone_device *tz, int mode)
{
	if (!mode)
		tz->active = 0;
	tz->enabled = mode;
	return 0;
}
static void *thermal_zone_device_priv(struct thermal_zone_device *tz) { return tz->priv; }
static int thermal_zone_device_is_enabled(struct thermal_zone_device *tz) { return tz->enabled; }
static int thermal_zone_is_present(struct thermal_zone_device *tz) { return tz->present; }
static int __thermal_zone_get_temp(struct thermal_zone_device *tz, int *temp)
{
	assert(tz->present);
	return tz->ops->get_temp(tz, temp);
}
/* Fixed-state cooling map, as in the source tree's legacy socd GPU/CPU/CDSP entries. */
static void handle_non_critical_trips(struct thermal_zone_device *tz, int i)
{
	struct thermal_trip *trip = &tz->trips[i];
	enum thermal_trend trend;

	assert(!tz->ops->get_trend(tz, trip, &trend));
	if (tz->mapped && i == 0) {
		if (tz->temperature >= trip->temperature && trend == THERMAL_TREND_RAISING)
			tz->active = 1;
		else if (trend == THERMAL_TREND_DROPPING)
			tz->active = 0;
	}
}

/* CORE */

static struct thermal_zone_device *devm_thermal_of_zone_register(struct device *dev,
		int id, void *priv, const struct thermal_zone_device_ops *ops)
{
	struct thermal_zone_device *tz;

	assert(id == 0 && dev->ptr == priv);
	if (fail_tz)
		return ERR_PTR(fail_tz);
	tz = calloc(1, sizeof(*tz));
	assert(tz);
#ifndef _WIN32
	assert(!pthread_rwlock_init(&tz->lock, NULL));
#endif
	tz->temperature = tz->last_temperature = THERMAL_TEMP_INVALID;
	tz->present = tz->enabled = 1;
	tz->ops = ops;
	tz->priv = priv;
	tz->trips = tz->trip_store;
	tz->mapped = with_map;
	tz->num_trips = with_map ? 3 : 2;
	tz->trips[0].temperature = with_map ? 90 : 100;
	tz->trips[1].temperature = tz->trips[2].temperature = 100;
	zone_count++;
	/* Registration enables the zone synchronously before returning its address. */
	thermal_zone_device_update(tz, THERMAL_EVENT_UNSPECIFIED);
	return tz;
}
static int thermal_zone_device_disable(struct thermal_zone_device *tz)
{
	assert(tz && !IS_ERR(tz) && tz->enabled && tz->present);
	disabled++;
	return tz->ops->change_mode(tz, 0);
}
static void devm_thermal_of_zone_unregister(struct device *dev, struct thermal_zone_device *tz)
{
	assert(tz && !IS_ERR(tz) && tz->present && !tz->enabled && !tz->active);
	assert(zone_count && !running_work);
	zone_count--;
	tz->present = 0;
#ifndef _WIN32
	assert(!pthread_rwlock_destroy(&tz->lock));
#endif
	free(tz);
}

/* DRIVER */

static struct bcl_soc_device *attach(struct platform_device *p)
{
	assert(!bcl_soc_probe(p) && p->data && p->data == p->dev.ptr);
	struct bcl_soc_device *b = p->data;

	assert(b->psy_nb.registered && b->soc_eval_work.pending);
	do_work(&b->soc_eval_work);
	return b;
}
static void release_storage(struct platform_device *p)
{
	free(p->dev.ptr);
	memset(p, 0, sizeof(*p));
}
static void detach(struct platform_device *p)
{
	struct bcl_soc_device *b = p->data;

	assert(!bcl_soc_remove(p));
	assert(b->soc_eval_work.cancelled && !b->soc_eval_work.pending && !b->psy_nb.registered);
	release_storage(p);
}
static void sample(struct bcl_soc_device *b, int cap)
{
	provider->cap = cap;
	assert(b->psy_nb.notifier_call(&b->psy_nb, PSY_EVENT_PROP_CHANGED, provider) == NOTIFY_OK);
	do_work(&b->soc_eval_work);
	assert(!provider->refs && provider->gets == provider->puts);
}
static void probe_failures(void)
{
	struct platform_device p = {0};

	fail_alloc = 1;
	assert(bcl_soc_probe(&p) == -ENOMEM && !p.data && !zone_count && !notifier_count);
	fail_alloc = 0;
	fail_tz = -EPROBE_DEFER;
	assert(bcl_soc_probe(&p) == -EPROBE_DEFER && !p.data && !zone_count && !notifier_count);
	release_storage(&p);
	fail_tz = 0;
	provider = &battery;
	battery.cap = 0;
	with_map = 1;
	fail_notifier = -EBUSY;
	assert(bcl_soc_probe(&p) == -EBUSY && !p.data && !zone_count && !notifier_count);
	assert(disabled == 1 && !cancelled);
	release_storage(&p);
	fail_notifier = 0;
}
static void stock_without_cooling_map(void)
{
	struct platform_device p = {0};
	struct power_supply other = { .desc = &usb_desc };
	int value = 777;

	with_map = 0;
	provider = NULL;
	notify_during_registration = 1;
	struct bcl_soc_device *b = attach(&p);
	struct thermal_zone_device *tz = b->tz_dev;
	notify_during_registration = 0;
	assert(tz->temperature == THERMAL_TEMP_INVALID);
	assert(tz->ops->get_temp(tz, &value) == -EAGAIN && value == 777);
	assert(battery_supply_callback(&b->psy_nb, PSY_EVENT_PROP_CHANGED, &other) == NOTIFY_DONE);
	assert(battery_supply_callback(&b->psy_nb, PSY_EVENT_PROP_CHANGED, NULL) == NOTIFY_DONE);
	assert(battery_supply_callback(&b->psy_nb, PSY_EVENT_PROP_CHANGED + 1, &battery) == NOTIFY_DONE);
	assert(!b->soc_eval_work.pending);
	provider = &battery;
	sample(b, 1);
	assert(tz->temperature == 99);
	sample(b, 0);
	assert(tz->temperature == 100 && tz->up[0] == 1 && tz->up[1] == 1 && !tz->active);
	sample(b, 1);
	assert(tz->temperature == 99 && tz->down[0] == 1 && tz->down[1] == 1 && !tz->active);
	sample(b, 100);
	assert(tz->temperature == 0);
	battery.error = -EIO;
	assert(tz->ops->get_temp(tz, &value) == -EIO && value == 777);
	battery.error = 0;
	for (int n = 0; n < 4; n++) {
		int invalid[] = { INT_MIN, -1, 101, INT_MAX };
		battery.cap = invalid[n];
		assert(tz->ops->get_temp(tz, &value) == -ERANGE && value == 777);
	}
	provider = &replacement;
	sample(b, 41);
	assert(tz->temperature == 59 && !battery.refs && !replacement.refs);
	detach(&p);
}
static void mapped_thresholds(void)
{
	struct platform_device p = {0};

	provider = &battery;
	battery.cap = 11;
	with_map = 1;
	struct bcl_soc_device *b = attach(&p);
	struct thermal_zone_device *tz = b->tz_dev;

	assert(tz->temperature == 89 && !tz->active);
	sample(b, 10);
	assert(tz->temperature == 90 && tz->active && tz->up[0] == 1);
	sample(b, 11);
	assert(!tz->active && tz->temperature == 89 && tz->down[0] == 1);
	sample(b, 9);
	assert(tz->active && tz->temperature == 91);
	int up = tz->up[0];
	int reads = battery.gets;
	battery.error = -EIO;
	sample(b, 100);
	assert(tz->up[0] == up && battery.gets == reads + 1);
	assert(tz->temperature == 91 && tz->active);
	battery.error = 0;
	sample(b, 101);
	assert(tz->up[0] == up && battery.gets == reads + 2);
	assert(tz->temperature == 91 && tz->active);
	tz->trips[0].hysteresis = 3;
	sample(b, 12);
	assert(battery.gets == reads + 3);
	assert(tz->active && tz->temperature == 88);
	sample(b, 13);
	assert(!tz->active && tz->temperature == 87);
	sample(b, 0);
	assert(tz->active);
	assert(battery_supply_callback(&b->psy_nb, PSY_EVENT_PROP_CHANGED, &battery) == NOTIFY_OK);
	detach(&p);
}
static int window_low, window_high;
static int capture_window(struct thermal_zone_device *tz, int low, int high)
{
	window_low = low;
	window_high = high;
	return 0;
}
static void multiple_zones_and_core_window(void)
{
	struct platform_device p1 = {0}, p2 = {0};
	struct thermal_zone_device_ops ops = bcl_soc_ops;

	provider = &battery;
	battery.cap = 11;
	with_map = 1;
	struct bcl_soc_device *one = attach(&p1);
	struct bcl_soc_device *two = attach(&p2);
	struct thermal_zone_device *tz = one->tz_dev;

	assert(zone_count == 2 && notifier_count == 2 && one != two);
	sample(one, 10);
	assert(tz->active && !two->tz_dev->active);
	/* Demonstrate why a strict set_trips window alone misses 90 -> 89. */
	ops.set_trips = capture_window;
	tz->ops = &ops;
	mutex_lock(&tz->lock);
	__thermal_zone_set_trips(tz);
	mutex_unlock(&tz->lock);
	assert(window_low == -INT_MAX && window_high == 100);
	sample(one, 9);
	assert(window_low == 90 && window_high == 100);
	sample(one, 0);
	assert(window_low == 90 && window_high == INT_MAX);
	detach(&p1);
	assert(zone_count == 1 && notifier_count == 1 && two->psy_nb.registered);
	sample(two, 0);
	assert(two->tz_dev->active);
	detach(&p2);
}
static void detach_thread(void *data) { detach(data); }
static void active_remove(void)
{
	struct platform_device p = {0};

	provider = &battery;
	battery.cap = 10;
	struct bcl_soc_device *b = attach(&p);
	event_init(&entered);
	event_init(&resume_read);
	event_init(&cancel_started);
	block_read = 1;
	schedule_work(&b->soc_eval_work);
	thread_create(&running_thread, do_work, &b->soc_eval_work);
	event_wait(&entered);
	/* A second notification can make the work pending while it is running. */
	assert(battery_supply_callback(&b->psy_nb, PSY_EVENT_PROP_CHANGED, &battery) == NOTIFY_OK);
	test_thread remove_thread;
	thread_create(&remove_thread, detach_thread, &p);
	event_wait(&cancel_started);
	assert(!notifier_count && battery.refs == 1 && zone_count == 1);
	event_set(&resume_read);
	thread_join(remove_thread);
	block_read = 0;
	event_destroy(&entered);
	event_destroy(&resume_read);
	event_destroy(&cancel_started);
}
int main(void)
{
	probe_failures();
	stock_without_cooling_map();
	mapped_thresholds();
	multiple_zones_and_core_window();
	active_remove();
	assert(!zone_count && !notifier_count && disabled == 6 && cancelled == 5 && !stop_pending);
	assert(!battery.refs && battery.gets == battery.puts);
	assert(!replacement.refs && replacement.gets == replacement.puts);
	return 0;
}
