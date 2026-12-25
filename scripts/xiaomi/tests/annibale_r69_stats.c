// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <errno.h>
#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>
#define __init
#define __exit
#define __packed __attribute__((packed))
#define __iomem
#define offsetofend(t, n) (offsetof(t, n) + sizeof(((t *)0)->n))
#define IS_ALIGNED(a,b) (!((a)% (b)))
#define pr_err(...) ((void)0)
#define pr_info(fmt,...) report(__VA_ARGS__)
static uint32_t sample(void);
#define readl_relaxed(p) sample()
#define report(...) consume(__VA_ARGS__)
typedef uint32_t u32;
typedef uint64_t u64;
struct resource { unsigned start, size; };
struct device_node { int id, refs; };
static struct device_node n[2];
static unsigned fail, maps, reads;
static uint32_t sample(void) { ++reads; return 7; }
static void consume(u64 value, ...) {}
static struct device_node *of_find_compatible_node(void *a, void *b, const char *c)
{
	unsigned i = !!strstr(c, "mpm2");
	if (fail == i+1) return NULL;
	n[i].id = i;
	n[i].refs++;
	return &n[i];
}
static void of_node_put(struct device_node *p)
{
	if (p) assert(p->refs-- == 1);
}
static bool of_device_is_available(struct device_node *p) { return fail != 3u+p->id; }
static unsigned resource_size(struct resource *p) { return p->size; }
static int of_address_to_resource(struct device_node *p, int index, struct resource *res)
{
	res->size = fail == 7u+p->id ? 3 : (p->id ? 4 : 16);
	res->start = fail == 9u+p->id ? 1 : 0;
	return fail == 5u+p->id;
}
static int of_property_read_u32(struct device_node *p, const char *key, u32 *v)
{
	assert(p->id == 1 && !strcmp(key, "clock-frequency"));
	*v = fail == 12 ? 0 : 32768;
	return fail == 11;
}
static void *of_iomap(struct device_node *p, int index)
{
	if (fail == 13u+p->id) return NULL;
	maps++;
	return p;
}
static void iounmap(void *p) { assert(p && maps--); }
/* BOOT */
static int s, r, syncs;
#define register_trace_android_vh_show_suspend_epoch_val(fn, d) (fail == 1 ? -ENOMEM : (s=1, 0))
#define register_trace_android_vh_show_resume_epoch_val(fn, d) (fail == 2 ? -EBUSY : (r=1, 0))
#define unregister_trace_android_vh_show_suspend_epoch_val(fn,d) do { assert(s && !r); s=0; } while (0)
#define unregister_trace_android_vh_show_resume_epoch_val(fn,d) do { assert(r); r=0; } while (0)
#define tracepoint_synchronize_unregister() do { assert(!s && !r); syncs++; } while (0)
/* EPOCH */
int main(void)
{
	for (fail = 1; fail <= 14; ++fail) {
		assert(boot_stats_init() < 0);
		assert(!maps && !reads && !n[0].refs && !n[1].refs);
	}
	fail = 0;
	assert(!boot_stats_init() && reads == 5 && !maps && !n[0].refs && !n[1].refs);
	fail = 1;
	assert(msm_show_epoch_init() == -ENOMEM && !s && !r && !syncs);
	fail = 2;
	assert(msm_show_epoch_init() == -EBUSY && !s && !r && syncs == 1);
	fail = 0;
	assert(!msm_show_epoch_init() && s && r);
	msm_show_epoch_exit();
	assert(!s && !r && syncs == 2);
	return 0;
}
