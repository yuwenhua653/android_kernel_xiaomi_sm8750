// SPDX-License-Identifier: GPL-2.0-only
/* Host-only LLCC monitor lifetime test. No hardware access. */
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef int64_t s64;
typedef s64 ktime_t;
#define BIT(n) (1u << (n))
#define GENMASK(h, l) ((UINT32_MAX >> (31 - (h))) & (UINT32_MAX << (l)))
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#define PAGE_SIZE 4096
#define EPROBE_DEFER 517
#define GFP_KERNEL 0
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define IS_ERR_OR_NULL(p) (!(p) || IS_ERR(p))
#define PTR_ERR(p) ((intptr_t)(p))
#define pr_err(...) ((void)0)
#define pr_err_ratelimited(...) ((void)0)
#define pr_info(...) ((void)0)
#define dev_warn(...) ((void)0)
#define scnprintf snprintf
#define HRTIMER_MODE_REL 0
#define HRTIMER_MODE_REL_PINNED 1
#define dev_get_drvdata(dev) ((dev)->data)
#define platform_get_drvdata(p) ((p)->dev.data)
#define platform_set_drvdata(p, v) ((p)->dev.data = (v))
#define INIT_WORK(w, f) ((w)->fn = (f))
#define hrtimer_init(t, c, m) ((t)->armed = false)
#define hrtimer_cancel(t) ((t)->armed = false)
#define hrtimer_start(t, p, m) do { assert((p) > 0); (t)->armed = true; } while (0)
#define hrtimer_forward_now(t, p) assert((t)->armed && (p) > 0)
#define mutex_init(m) ((m)->live = true)
#define mutex_lock(m) do { assert((m)->live && !(m)->held); (m)->held = true; } while (0)
#define mutex_unlock(m) do { assert((m)->held); (m)->held = false; } while (0)
#define device_property_present(d, k) ((d)->has_clock)

enum hrtimer_restart { HRTIMER_NORESTART, HRTIMER_RESTART };
struct hrtimer { bool armed; enum hrtimer_restart (*function)(struct hrtimer *); };
struct work_struct { bool queued; void (*fn)(struct work_struct *); };
struct mutex { bool live, held; };
struct regmap { unsigned int sample; };
struct clk { int refs; };
struct device { struct device *parent; void *data; int kobj; bool has_clock; };
struct device_attribute { int unused; };
struct platform_device { struct device dev; };
struct llcc_drv_data {
	struct regmap **regmaps, *bcast_regmap;
	u32 version, num_banks;
};

/* STRUCTS */

static struct llcc_perfmon_private priv;
static struct regmap bcast, bank0 = { 5 }, bank1 = { 8 }, *maps[] = { &bank0, &bank1 };
static struct clk qdss;
static struct event_port_ops feac_port_ops, ferc_port_ops, fewc_port_ops, beac_port_ops;
static struct event_port_ops ewb_port_ops, berc_port_ops, trp_port_ops, drp_port_ops;
static struct event_port_ops pmgr_port_ops, lcp_port_ops;
static int llcc_perfmon_group, fail_clk, fail_enable, fail_add, fail_alloc;
static int reads, writes, fail_read, fail_write, dumps;
static bool exposed, null_clock;
static u32 mode, programmed;

static int regmap_read(struct regmap *map, unsigned int offset, u32 *val)
{
	if (++reads == fail_read)
		return -EIO;
	if (map != &bcast)
		*val = map->sample;
	else if (offset == LLCC_COMMON_STATUS0(priv.version))
		*val = 2 << NUM_MC_SHIFT;
	else if (offset == PERFMON_MODE(priv.version))
		*val = mode;
	else
		*val = 0;
	return 0;
}

static int regmap_write(struct regmap *map, unsigned int offset, u32 val)
{
	assert(map == &bcast);
	if (++writes == fail_write)
		return -EIO;
	if (offset == PERFMON_MODE(priv.version))
		mode = val;
	if (offset == PERFMON_NUM_CNTRS_DUMP_CFG(priv.version))
		programmed = val;
	if (offset == PERFMON_DUMP(priv.version))
		dumps++;
	return 0;
}

static struct clk *devm_clk_get(struct device *dev, const char *name)
{
	assert(dev->has_clock && !strcmp(name, "qdss_clk"));
	if (null_clock)
		return NULL;
	return fail_clk ? (struct clk *)(intptr_t)fail_clk : &qdss;
}

static int clk_prepare_enable(struct clk *c)
{
	if (fail_enable)
		return fail_enable;
	if (c)
		assert(++c->refs == 1);
	return 0;
}

static void clk_disable_unprepare(struct clk *c)
{
	if (c)
		assert(--c->refs == 0);
}

static void *devm_kzalloc(struct device *dev, size_t size, int flags)
{
	assert(size == sizeof(priv) && !exposed && !priv.mutex.live);
	memset(&priv, 0, sizeof(priv));
	return fail_alloc ? NULL : &priv;
}

static int sysfs_create_group(int *kobj, int *group)
{
	assert(container_of(kobj, struct device, kobj)->data == &priv);
	assert(priv.mutex.live && priv.dump_work.fn && priv.hrtimer.function);
	assert(!priv.hrtimer.armed && !priv.running && !qdss.refs);
	assert(priv.port_ops[EVENT_PORT_FEAC] && priv.port_ops[EVENT_PORT_LCP]);
	assert(!exposed);
	if (fail_add) {
		/* A sysfs callback could already have run during group creation. */
		priv.running = true;
		qdss.refs = 1;
		priv.hrtimer.armed = true;
		priv.dump_work.queued = true;
		return -ENOMEM;
	}
	exposed = true;
	return 0;
}

static void sysfs_remove_group(int *kobj, int *group)
{
	assert(exposed && priv.mutex.live && !priv.mutex.held);
	exposed = false;
}

static void schedule_work(struct work_struct *work)
{
	assert(exposed && priv.hrtimer.armed && priv.running);
	work->queued = true;
}

static void cancel_work_sync(struct work_struct *work)
{
	assert(!priv.hrtimer.armed && !priv.mutex.held && !exposed && !priv.running);
	work->queued = false;
}

static void mutex_destroy(struct mutex *m)
{
	assert(!m->held && m->live && !priv.dump_work.queued && !exposed && !qdss.refs);
	m->live = false;
}

static int kstrtoul(const char *s, unsigned int base, unsigned long *value)
{
	char *end;
	*value = strtoul(s, &end, base);
	return end == s || *end ? -EINVAL : 0;
}

static int kstrtos64(const char *s, unsigned int base, s64 *value)
{
	char *end;
	*value = strtoll(s, &end, base);
	return end == s || *end ? -EINVAL : 0;
}

/* DRIVER */

static void fire(void)
{
	assert(priv.hrtimer.armed);
	assert(priv.hrtimer.function(&priv.hrtimer) == HRTIMER_RESTART);
	assert(priv.dump_work.queued);
}

static void flush_sample(void)
{
	assert(priv.dump_work.queued);
	priv.dump_work.queued = false;
	priv.dump_work.fn(&priv.dump_work);
}

#define START(s) perfmon_start_store(&pdev.dev, NULL, s, strlen(s))
#define PERIOD(s) perfmon_ns_periodic_dump_store(&pdev.dev, NULL, s, strlen(s))
#define EXPECT_FAIL(err) do { \
	assert(llcc_perfmon_probe(&pdev) == (err)); \
	assert(!pdev.dev.data && !exposed && !qdss.refs && !priv.mutex.live); \
} while (0)

int main(void)
{
	struct platform_device pdev = { .dev.has_clock = true };
	struct device parent = { 0 };
	struct llcc_drv_data llcc = {
		.regmaps = maps, .bcast_regmap = &bcast,
		.version = LLCC_VERSION_6, .num_banks = 2,
	};
	char buf[PAGE_SIZE];

	EXPECT_FAIL(-ENODEV);
	pdev.dev.parent = &parent;
	EXPECT_FAIL(-EPROBE_DEFER);
	parent.data = &llcc;
	llcc.num_banks = NUM_CHANNELS + 1;
	EXPECT_FAIL(-ENODEV);
	llcc.num_banks = 0;
	EXPECT_FAIL(-ENODEV);
	llcc.num_banks = 2;
	maps[1] = NULL;
	EXPECT_FAIL(-ENODEV);
	maps[1] = &bank1;
	fail_alloc = 1;
	EXPECT_FAIL(-ENOMEM);
	fail_alloc = 0;
	fail_clk = -EPROBE_DEFER;
	EXPECT_FAIL(-EPROBE_DEFER);
	fail_clk = -ENOENT;
	EXPECT_FAIL(-ENOENT);
	fail_clk = 0;
	null_clock = true;
	EXPECT_FAIL(-ENODEV);
	null_clock = false;
	fail_read = reads + 1;
	EXPECT_FAIL(-EIO);
	fail_read = reads + 2;
	EXPECT_FAIL(-EIO);
	fail_add = 1;
	EXPECT_FAIL(-ENOMEM);
	assert(!priv.hrtimer.armed && !priv.dump_work.queued && !qdss.refs);
	fail_add = 0;
	writes = 0;
	assert(!llcc_perfmon_probe(&pdev));
	assert(priv.num_mc == 2 && priv.port_ops[EVENT_PORT_EWB] == &ewb_port_ops);
	assert(!writes && !priv.running && !priv.hrtimer.armed);
	assert(START("1") == -EINVAL && START("off") == -EINVAL);
	assert(PERIOD("10000") == 5 && !priv.hrtimer.armed);
	assert(PERIOD("-1") == -EINVAL && priv.expires == 10000);
	priv.configured_cntrs = 2;
	fail_enable = -EAGAIN;
	assert(START("1") == -EAGAIN && !qdss.refs && !writes);
	fail_enable = 0;
	fail_read = reads + 1;
	assert(START("1") == -EIO && !qdss.refs && !priv.running);
	fail_write = writes + 2;
	assert(START("1") == -EIO && !qdss.refs && !priv.running && !priv.hrtimer.armed);
	assert(!(mode & MONITOR_EN));
	fail_write = writes + 1;
	assert(START("1") == -EIO && !qdss.refs && !priv.running);
	assert(START("1") == 1 && START("1") == 1 && qdss.refs == 1);
	assert((mode & MONITOR_EN) && programmed == 1 && priv.hrtimer.armed);
	assert(PERIOD("1000") == 4 && priv.hrtimer.armed);
	assert(PERIOD("-5") == -EINVAL && priv.hrtimer.armed && priv.expires == 1000);
	fire();
	assert(!dumps);
	flush_sample();
	assert(dumps == 1);
	assert(priv.configured[0].counter_dump[0] == 5);
	assert(priv.configured[1].counter_dump[1] == 8);
	fire();
	assert(PERIOD("0") == 1 && !priv.hrtimer.armed);
	flush_sample();
	assert(dumps == 1);
	assert(PERIOD("1000") == 4);
	fire();
	assert(START("0") == 1 && START("0") == 1 && !qdss.refs);
	flush_sample();
	assert(dumps == 1 && !(mode & MONITOR_EN) && !priv.hrtimer.armed);
	assert(START("1") == 1);
	fail_read = reads + 1;
	assert(perfmon_counter_dump_show(&pdev.dev, NULL, buf) == -EIO);
	assert(!priv.mutex.held);
	/* On V6, EWB shares the BEAC selector, but not its paired counters. */
	priv.configured[0].port_sel = EVENT_PORT_EWB;
	priv.configured[1].port_sel = EVENT_PORT_EWB;
	assert(perfmon_counter_dump_show(&pdev.dev, NULL, buf) > 0);
	assert(strstr(buf, "0x000000000000001a") && !strstr(buf, "0x0000000000000034"));
	fire();
	assert(!llcc_perfmon_remove(&pdev));
	assert(!pdev.dev.data && !priv.hrtimer.armed && !priv.dump_work.queued);
	assert(!qdss.refs && !exposed && !priv.mutex.live);

	pdev.dev.has_clock = false;
	llcc.version = LLCC_VERSION_5;
	assert(!llcc_perfmon_probe(&pdev));
	assert(!priv.clock && priv.port_ops[EVENT_PORT_BEAC] == &beac_port_ops);
	priv.configured_cntrs = 2;
	assert(START("1") == 1 && !qdss.refs && priv.running);
	fail_write = writes + 1;
	assert(START("0") == -EIO && !priv.running && !priv.hrtimer.armed);
	assert(!llcc_perfmon_remove(&pdev) && !pdev.dev.data && !exposed);
	puts("LLCC monitor probe rollback, deferred sampling, QDSS and teardown passed");
	return 0;
}
