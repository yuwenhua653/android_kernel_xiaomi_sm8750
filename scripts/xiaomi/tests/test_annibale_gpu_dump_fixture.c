// SPDX-License-Identifier: GPL-2.0-only
/* Host-only devres ledger and mock memory targets. No device I/O. */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef _WIN32
#include <pthread.h>
#endif

typedef uint8_t u8;
typedef uint32_t u32;
#define __iomem
#define GFP_KERNEL 0
#define EPROBE_DEFER 517
#define ERR_PTR(code) ((void *)(intptr_t)(code))
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define PTR_ERR_OR_ZERO(p) (IS_ERR(p) ? PTR_ERR(p) : 0)
#define pr_debug(...) ((void)0)
#define dev_err_probe(d, err, ...) (err)
#define IS_ALIGNED(n, a) ((n) % (a) == 0)
#define resource_size(r) ((r)->size)
#ifndef _WIN32
struct mutex { pthread_mutex_t m; };
#define mutex_init(x) assert(!pthread_mutex_init(&(x)->m, NULL))
#define mutex_lock(x) assert(!pthread_mutex_lock(&(x)->m))
#define mutex_unlock(x) assert(!pthread_mutex_unlock(&(x)->m))
#define release_mutex(x) assert(!pthread_mutex_destroy(&(x)->m))
#else
struct mutex { int held; };
#define mutex_init(x) ((x)->held = 0)
#define mutex_lock(x) assert(!(x)->held++)
#define mutex_unlock(x) assert((x)->held-- == 1)
#define release_mutex(x) assert(!(x)->held)
#endif

enum fault {
	NONE, NO_NAME, ALLOC, CELL, NODE, ACTION, DISABLED, UNTRANSLATED,
	UNALIGNED, SHORT_RANGE, REGISTER, MAP
};
static enum fault fault;
struct resource { unsigned start, size; };
struct nvmem_cell { int held; };
struct device_node { int refs; };
struct action { void (*fn)(void *); void *data; };
struct device {
	struct device_node *of_node;
	struct action actions[4];
	int count;
};
struct platform_device { struct device dev; };
struct thermal_cooling_device { void *devdata; };
struct thermal_cooling_device_ops {
	int (*set_cur_state)(struct thermal_cooling_device *, unsigned long);
	int (*get_cur_state)(struct thermal_cooling_device *, unsigned long *);
	int (*get_max_state)(struct thermal_cooling_device *, unsigned long *);
};
static struct device_node board, imem;
static struct nvmem_cell cell;
static struct thermal_cooling_device cdev;
static const struct thermal_cooling_device_ops *ops;
static bool lock_ready;
static char cleanup[5];
static int released, maps, unmaps, writes, mmio, rc = 1;
static u8 sdam;
static u32 reg = 42;

static void record(char id)
{
	assert(released < 4);
	cleanup[released++] = id;
	cleanup[released] = 0;
}

static void manage(struct device *dev, void (*fn)(void *), void *data)
{
	struct action *a;

	assert(dev->count < 4);
	a = &dev->actions[dev->count++];
	a->fn = fn;
	a->data = data;
}

static void drain(struct device *dev, const char *expected)
{
	while (dev->count) {
		struct action a = dev->actions[--dev->count];

		a.fn(a.data);
	}
	assert(!strcmp(cleanup, expected));
	assert(!cdev.devdata && !ops && !cell.held && !imem.refs && !lock_ready);
	assert(maps == unmaps);
	released = 0;
	cleanup[0] = 0;
}

static int of_property_read_string(struct device_node *np, const char *key, const char **name)
{
	assert(np == &board && !strcmp(key, "nvmem-cell-names"));
	if (fault == NO_NAME)
		return -EINVAL;
	*name = "wr_thermal_flag";
	return 0;
}

static void free_data(void *ptr);
static void *devm_kzalloc(struct device *dev, size_t n, int flags)
{
	void *data;

	if (fault == ALLOC)
		return NULL;
	data = calloc(1, n);
	assert(data);
	manage(dev, free_data, data);
	return data;
}

static void release_cell(void *ptr)
{
	assert(ptr == &cell && cell.held == 1 && !imem.refs && !ops);
	cell.held = 0;
	record('C');
}

static struct nvmem_cell *devm_nvmem_cell_get(struct device *dev, const char *name)
{
	assert(!strcmp(name, "wr_thermal_flag"));
	if (fault == CELL)
		return ERR_PTR(-EPROBE_DEFER);
	assert(!cell.held++);
	manage(dev, release_cell, &cell);
	return &cell;
}

static struct device_node *of_find_compatible_node(void *from, void *type, const char *name)
{
	assert(!from && !type && !strcmp(name, "qcom,msm-imem-gpu-dump-skip"));
	if (fault == NODE)
		return NULL;
	assert(!imem.refs++);
	return &imem;
}

static void of_node_put(struct device_node *np)
{
	assert(np == &imem && cell.held && !ops && imem.refs-- == 1);
	record('N');
}

static int devm_add_action_or_reset(struct device *dev, void (*fn)(void *), void *ptr)
{
	if (fault == ACTION) {
		fn(ptr);
		return -ENOMEM;
	}
	manage(dev, fn, ptr);
	return 0;
}

static bool of_device_is_available(struct device_node *np)
{
	assert(np == &imem && np->refs);
	return fault != DISABLED;
}

static int of_address_to_resource(struct device_node *np, int idx, struct resource *res)
{
	assert(np == &imem && np->refs && idx == 0);
	res->start = fault == UNALIGNED ? 0x102 : 0x100;
	res->size = fault == SHORT_RANGE ? 3 : 4;
	return fault == UNTRANSLATED ? -EINVAL : 0;
}

static void release_cdev(void *ptr)
{
	unsigned long value;

	assert(ptr == &cdev && imem.refs && cell.held && ops);
	assert(!ops->get_cur_state(&cdev, &value));
	cdev.devdata = NULL;
	ops = NULL;
	record('T');
}

static struct thermal_cooling_device *devm_thermal_of_cooling_device_register(
	struct device *dev, struct device_node *np, char *name, void *data,
	const struct thermal_cooling_device_ops *callbacks)
{
	assert(dev->count == 3 && imem.refs && cell.held && np == &board);
	assert(!strcmp(name, "gpu-dump-skip-cdev"));
	lock_ready = true;
	if (fault == REGISTER)
		return ERR_PTR(-EBUSY);
	cdev.devdata = data;
	ops = callbacks;
	manage(dev, release_cdev, &cdev);
	return &cdev;
}

static void *of_iomap(struct device_node *np, int idx)
{
	assert(np == &imem && imem.refs == 1 && !idx && maps == unmaps);
	if (fault == MAP)
		return NULL;
	maps++;
	return &reg;
}

static void iounmap(void *addr)
{
	assert(addr == &reg && ++unmaps == maps);
}

static int nvmem_cell_write(struct nvmem_cell *target, void *buf, size_t len)
{
	assert(target == &cell && cell.held && len == 1 && maps == unmaps + 1);
	assert(*(u8 *)buf <= 1);
	writes++;
	if (rc == 1)
		sdam = *(u8 *)buf;
	return rc;
}

static void __raw_writel(u32 value, void *addr);

/* DRIVER */

static void free_data(void *ptr)
{
	struct gpu_dump_skip_cdev *data = ptr;

	assert(!cell.held && !imem.refs && !ops);
	if (lock_ready) {
		release_mutex(&data->lock);
		lock_ready = false;
	}
	free(ptr);
	record('F');
}

static void __raw_writel(u32 value, void *addr)
{
	struct gpu_dump_skip_cdev *data = cdev.devdata;

	assert(addr == &reg && data->state != value);
	assert(maps == unmaps + 1 && rc == 1 && sdam == value);
	reg = value;
	mmio++;
}

static unsigned long read_state(void)
{
	unsigned long value;

	assert(!ops->get_cur_state(&cdev, &value) && value <= 1);
	return value;
}

#ifndef _WIN32
static void *race(void *data)
{
	for (int i = 0; i < 600; i++) {
		if (data)
			assert(!ops->set_cur_state(&cdev, i % 2));
		read_state();
	}
	return NULL;
}
#endif

int main(void)
{
	struct platform_device pdev = { .dev.of_node = &board };
	const struct {
		enum fault fault;
		int error;
		const char *order;
	} probes[] = {
		{ NO_NAME, 0, "" }, { ALLOC, -ENOMEM, "" }, { CELL, -EPROBE_DEFER, "F" },
		{ NODE, -ENOENT, "CF" }, { ACTION, -ENOMEM, "NCF" },
		{ DISABLED, -ENODEV, "NCF" }, { UNTRANSLATED, -EINVAL, "NCF" },
		{ UNALIGNED, -EINVAL, "NCF" }, { SHORT_RANGE, -EINVAL, "NCF" },
		{ REGISTER, -EBUSY, "NCF" },
	};
	unsigned long max;

	for (size_t i = 0; i < sizeof(probes) / sizeof(probes[0]); i++) {
		fault = probes[i].fault;
		assert(gpu_dump_skip_probe(&pdev) == probes[i].error);
		drain(&pdev.dev, probes[i].order);
		assert(!maps && !writes && !mmio);
	}

	fault = NONE;
	assert(!gpu_dump_skip_probe(&pdev));
	assert(!ops->get_max_state(&cdev, &max) && max == 1 && read_state() == 1);
	assert(ops->set_cur_state(&cdev, 2) == -EINVAL);
	assert(ops->set_cur_state(&cdev, ULONG_MAX) == -EINVAL);
	assert(!maps && !writes && !mmio);
	/* The startup sentinel reports one but must not suppress the first write. */
	assert(!ops->set_cur_state(&cdev, 1));
	assert(maps == 1 && writes == 1 && mmio == 1 && reg == 1);
	assert(!ops->set_cur_state(&cdev, 1) && maps == 1);

	fault = MAP;
	assert(ops->set_cur_state(&cdev, 0) == -ENOMEM);
	assert(read_state() == 1 && writes == 1 && mmio == 1 && reg == 1);
	fault = NONE;
	for (rc = -1; rc <= 2; rc++) {
		if (rc == 1)
			continue;
		assert(ops->set_cur_state(&cdev, 0) == (rc < 0 ? rc : -EIO));
		assert(read_state() == 1 && reg == 1 && mmio == 1 && maps == unmaps);
	}
	rc = 1;
	assert(!ops->set_cur_state(&cdev, 0));
	assert(read_state() == 0 && reg == 0 && sdam == 0 && mmio == 2);
	assert(!ops->set_cur_state(&cdev, 0) && mmio == 2);
#ifndef _WIN32
	pthread_t t[3];

	for (int i = 0; i < 3; i++)
		assert(!pthread_create(&t[i], NULL, race, i ? &cdev : NULL));
	for (int i = 0; i < 3; i++)
		assert(!pthread_join(t[i], NULL));
	assert(reg == sdam && reg == read_state());
#endif
	drain(&pdev.dev, "TNCF");
	assert(!gpu_dump_skip_probe(&pdev));
	assert(!ops->set_cur_state(&cdev, 0));
	drain(&pdev.dev, "TNCF");
	puts("GPU dump: 10 probe cases, reverse devres, mapping, short write and retry passed");
	return 0;
}
