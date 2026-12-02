/* SPDX-License-Identifier: GPL-2.0-only */
#include <ctype.h>
#define MCA_EVENT_NOTIFY_SIZE 128
#define MCA_EVENT_WR_BUF_SIZE 128
#define UEVENT_NUM_ENVP 64
#define KOBJ_CHANGE 1
struct mca_event_notify_data { const char *event; int event_len; };
struct device { int kobj, refs; };
struct device_attribute { int dummy; };
static struct device *mca_event_dev;
static DEFINE_MUTEX(mca_event_dev_lock);
static const char *expected[] = { "MCA_LOG_FULL_EVENT", "POWER_SUPPLY_QUICK_CHARGE_TYPE=0" };
static int expected_count, calls, send_error, allocations, fail_at;
static struct device *get_device(struct device *d) { if (d) d->refs++; return d; }
static void put_device(struct device *d) { assert(d->refs > 0); d->refs--; }
static int kobject_uevent_env(int *k, int action, char **env)
{
	int i;
	assert(k && action == KOBJ_CHANGE && mutex_depth == 0);
	for (i = 0; i < expected_count; i++)
		assert(env[i] && !strcmp(env[i], expected[i]));
	assert(!env[i]); calls++; return send_error;
}
static void *test_alloc(size_t n, size_t size, bool zero)
{
	void *p;
	if (++allocations == fail_at)
		return NULL;
	p = malloc(n * size); assert(p); memset(p, zero ? 0 : 0x7f, n * size); return p;
}
#define kmalloc_array(n,s,g) test_alloc(n,s,false)
#define kcalloc(n,s,g) test_alloc(n,s,true)
#define kfree(p) free(p)
/* PRODUCTION */
int main(void)
{
	struct device d = { 0 };
	struct mca_event_notify_data data[] = { { expected[0], 18 }, { expected[1], 32 } };
	int i;
	assert(mca_event_send_one(data) == -ENODEV);
	mca_event_dev = &d; expected_count = 2;
	assert(mca_event_send_multiple(data, 2) == 0 && calls == 1 && !d.refs);
	for (i = 1; i <= 2; i++) {
		allocations = 0; fail_at = i;
		assert(mca_event_send_multiple(data, 2) == -ENOMEM && calls == 1);
	}
	fail_at = 0; data[1].event_len = -1;
	assert(mca_event_send_multiple(data, 2) == -EINVAL && calls == 1);
	assert(mca_event_send_multiple(data, UINT_MAX) == -EINVAL);
	expected_count = 1; send_error = -EIO;
	assert(mca_event_send_one(data) == -EIO && !d.refs);
	assert(trigger_store(&d, NULL, "MCA_LOG_FULL_EVENT\n", 19) == -EIO);
	assert(trigger_store(&d, NULL, "A=B\nC=D", 7) == -EINVAL);
	return 0;
}
