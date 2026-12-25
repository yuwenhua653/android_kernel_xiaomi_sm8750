// SPDX-License-Identifier: GPL-2.0-only
/* No hardware access. The production driver bodies are inserted below. */
#include <assert.h>
#include <errno.h>
#include <stdarg.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
#define U8_MAX UINT8_MAX
#define EPROBE_DEFER 517
#define BIT(i) (1UL << (i))
#define ARRAY_SIZE(a) ((int)(sizeof(a) / sizeof((a)[0])))
#define GFP_KERNEL 0
#define NOTIFY_OK 1
#define ERR_PTR(e) ((void *)(intptr_t)(e))
#define PTR_ERR(p) ((intptr_t)(p))
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define container_of(p, t, f) ((t *)((char *)(p) - offsetof(t, f)))
#define MODULE_DEVICE_TABLE(...)
#define MODULE_DESCRIPTION(...)
#define MODULE_LICENSE(...)
#define of_match_ptr(p) (p)
#define module_platform_driver(d) static void *use_##d __attribute__((unused)) = &(d)
#define dev_warn(...) ((void)0)
#define dev_err(...) ((void)0)
#define pr_debug(...) ((void)0)
#define pr_info(...) ((void)0)
#define panic(...) (++panics)
#define strscpy(d, s, n) snprintf(d, n, "%s", s)

struct device { void *of_node; };
struct platform_device { struct device dev; void *data; };
struct of_device_id { const char *compatible; };
struct platform_driver {
	int (*probe)(struct platform_device *);
	int (*remove)(struct platform_device *);
	struct { const char *name; const struct of_device_id *of_match_table; } driver;
};
struct notifier_block {
	int (*notifier_call)(struct notifier_block *, unsigned long, void *);
	int priority;
};
struct nvmem_cell { int active; };
struct nvmem_device { u8 mem[0xc0]; };
enum pon_restart_reason { DUMMY };
#define platform_set_drvdata(p, v) ((p)->data = (v))
#define platform_get_drvdata(p) ((p)->data)

static struct platform_device pdev;
static struct nvmem_device banks[2];
static struct nvmem_cell cell;
static struct notifier_block *nb;
static int allocs, alloc_fail, get_fail, cell_fail, register_fail;
static int writes, reason, lookups, count, reads, read_fail, read_err;
static int panics, contexts, messages, destroys;
static bool legacy, indexed, panic_flag, fallback, ipc_fail;
static struct { void *p; void (*release)(void *); } resources[8];
static int depth;

static int scnprintf(char *dst, size_t n, const char *fmt, ...)
{
	va_list args;
	va_start(args, fmt);
	int len = vsnprintf(dst, n, fmt, args);
	va_end(args);
	assert(len >= 0);
	return (size_t)len < n ? len : (n ? (int)n - 1 : 0);
}

static void *manage(void *p, void (*release)(void *))
{
	assert(p && depth < ARRAY_SIZE(resources));
	resources[depth].p = p;
	resources[depth++].release = release;
	return p;
}

static void release_all(void)
{
	while (depth) {
		--depth;
		resources[depth].release(resources[depth].p);
	}
	assert(!nb && !cell.active && !contexts);
	pdev.data = NULL;
}

static void *devm_kcalloc(struct device *dev, size_t n, size_t size, int flags)
{
	if (++allocs == alloc_fail)
		return NULL;
	return manage(calloc(n, size), free);
}
#define devm_kzalloc(dev, n, f) devm_kcalloc(dev, 1, n, f)

static bool of_property_read_bool(void *node, const char *name)
{
	if (!strcmp(name, "qcom,no-nvmem-cell-support"))
		return fallback;
	assert(!strcmp(name, "qcom,pmic-fault-panic"));
	return panic_flag;
}

static void release_cell(void *p)
{
	assert(!nb && p == &cell && cell.active);
	cell.active = 0;
}

static struct nvmem_cell *devm_nvmem_cell_get(struct device *dev, const char *name)
{
	assert(!fallback && !strcmp(name, "restart_reason") && !cell.active);
	if (cell_fail)
		return ERR_PTR(cell_fail);
	cell.active = 1;
	return manage(&cell, release_cell);
}

static void unregister_nb(void *p)
{
	assert(nb && p == nb && (fallback || cell.active));
	nb = NULL;
}

static int devm_register_reboot_notifier(struct device *dev, struct notifier_block *n)
{
	assert(!nb && (fallback || cell.active));
	if (register_fail)
		return register_fail;
	nb = manage(n, unregister_nb);
	return 0;
}

static int nvmem_cell_write(struct nvmem_cell *c, void *buf, size_t len)
{
	assert(!fallback && c == &cell && c->active && len == 1);
	writes++;
	reason = *(u8 *)buf;
	return 0;
}

static int qpnp_pon_set_restart_reason(enum pon_restart_reason value)
{
	assert(fallback && !cell.active);
	writes++;
	reason = value;
	return 0;
}

static int of_count_phandle_with_args(void *node, const char *name, const char *args)
{
	assert(!strcmp(name, "nvmem"));
	return count;
}

static int of_property_match_string(void *node, const char *key, const char *name)
{
	assert(!strcmp(key, "nvmem-names"));
	if (!strcmp(name, "pon_log0"))
		return indexed ? 0 : -ENODATA;
	assert(!strcmp(name, "pon_log"));
	return legacy ? 0 : -ENODATA;
}

static struct nvmem_device *devm_nvmem_device_get(struct device *dev, const char *name)
{
	int i = lookups++;
	assert(i < ARRAY_SIZE(banks));
	assert(!strcmp(name, i ? "pon_log1" : indexed ? "pon_log0" : "pon_log"));
	return lookups == get_fail ? ERR_PTR(-EPROBE_DEFER) : &banks[i];
}

static int nvmem_device_read(struct nvmem_device *dev, unsigned int addr,
			     size_t len, void *dst)
{
	assert(len && addr >= 0x45 && addr + len <= sizeof(dev->mem));
	if (++reads == read_fail) {
		if (read_err)
			return read_err;
		--len;
	}
	memcpy(dst, dev->mem + addr, len);
	return len;
}

static void *ipc_log_context_create(int pages, const char *name, int flags)
{
	assert(!contexts && !strcmp(name, "pmic_pon"));
	if (ipc_fail)
		return NULL;
	contexts++;
	return &contexts;
}

static int ipc_log_context_destroy(void *ctx)
{
	assert(ctx == &contexts && contexts == 1);
	contexts--;
	destroys++;
	return 0;
}

static int ipc_log_string(void *ctx, const char *fmt, ...)
{
	assert(ctx == &contexts && contexts == 1);
	messages++;
	return 0;
}

/* REBOOT */
/* PON */

static void reset(void)
{
	assert(!depth && !contexts && !cell.active && !nb && !pdev.data);
	allocs = alloc_fail = get_fail = cell_fail = register_fail = 0;
	writes = reason = lookups = reads = read_fail = read_err = 0;
	panics = messages = destroys = 0;
	legacy = panic_flag = fallback = ipc_fail = false;
	indexed = true;
	count = ARRAY_SIZE(banks);
	memset(banks, 0, sizeof(banks));
	banks[0].mem[REG_SDAM_COUNT] = count - 1;
	banks[0].mem[REG_PUSH_PTR] = REG_FIFO_DATA_START;
}

static void test_reboot(void)
{
	char *cmd[] = { "recovery", "bootloader", "rtc", "dm-verity device corrupted",
			"dm-verity enforcing", "keys clear" };

	reset();
	alloc_fail = 1;
	assert(qcom_reboot_reason_probe(&pdev) == -ENOMEM);
	release_all();
	reset();
	cell_fail = -EPROBE_DEFER;
	assert(qcom_reboot_reason_probe(&pdev) == -EPROBE_DEFER && !nb);
	release_all();
	for (int mode = 0; mode < 2; ++mode) {
		reset();
		fallback = mode;
		register_fail = -EBUSY;
		assert(qcom_reboot_reason_probe(&pdev) == -EBUSY && !nb);
		release_all();
		reset();
		fallback = mode;
		assert(!qcom_reboot_reason_probe(&pdev) && nb && nb->priority == 255);
		assert(nb->notifier_call(nb, 0, NULL) == NOTIFY_OK);
		assert(nb->notifier_call(nb, 0, "unlisted") == NOTIFY_OK && !writes);
		for (int i = 0; i < ARRAY_SIZE(cmd); ++i) {
			assert(nb->notifier_call(nb, 0, cmd[i]) == NOTIFY_OK);
			assert(reason == i + 1 && writes == i + 1);
		}
		release_all();
	}
}

static void test_fifo(void)
{
	struct nvmem_device *devs[] = { &banks[0], &banks[1] };
	struct pmic_pon_log_dev pon = { .nvmem = devs, .nvmem_count = 2 };
	struct pmic_pon_log_entry entry;
	u8 *bytes = (u8 *)&entry;

	reset();
	assert(pmic_pon_read(devs[0], 0x44, 1, bytes) == -EINVAL);
	assert(pmic_pon_read(devs[0], 0x45, 0, bytes) == -EINVAL);
	assert(pmic_pon_read(devs[0], 0xbf, 2, bytes) == -EINVAL);
	assert(pmic_pon_read(devs[0], 0xc0, 1, bytes) == -EINVAL);
	assert(pmic_pon_read(devs[0], UINT32_MAX, 3, bytes) == -EINVAL);
	assert(!reads && pmic_pon_log_read_entry(&pon, 0, &entry) == -EINVAL);
	for (int n = 1; n <= 2; ++n) {
		int size = n * FIFO_SIZE;
		pon.sdam_fifo_count = n;
		for (int i = 0; i < size; ++i)
			devs[i / FIFO_SIZE]->mem[REG_FIFO_DATA_START + i % FIFO_SIZE] = i;
		for (int i = 0; i < 2 * size; ++i) {
			assert(!pmic_pon_log_read_entry(&pon, i, &entry));
			for (int j = 0; j < 4; ++j)
				assert(bytes[j] == (i + j) % size);
		}
	}
	pon.sdam_fifo_count = 3;
	assert(pmic_pon_log_read_entry(&pon, 0, &entry) == -EINVAL);
	pon.sdam_fifo_count = 2;
	assert(pmic_pon_log_parse(&pon) == -EINVAL);
	for (int j = 1; j <= 2; ++j) {
		read_fail = reads + j;
		assert(pmic_pon_log_read_entry(&pon, FIFO_SIZE - 2, &entry) == -EIO);
	}
}

static void probe(int want, int expected_destroy)
{
	assert(pmic_pon_log_probe(&pdev) == want);
	if (!want) {
		assert(pdev.data);
		assert(!pmic_pon_log_remove(&pdev));
	} else {
		assert(!pdev.data);
	}
	assert(destroys == expected_destroy);
	release_all();
}

static void test_ring_order(void)
{
	for (int n = 1; n <= 2; ++n) {
		int size = n * FIFO_SIZE;
		int entries = size / FIFO_ENTRY_SIZE;

		for (int end = 0; end < size; ++end) {
			reset();
			count = n;
			banks[0].mem[REG_SDAM_COUNT] = n - 1;
			banks[0].mem[REG_PUSH_SDAM_NUM] = end / FIFO_SIZE;
			banks[0].mem[REG_PUSH_PTR] = REG_FIFO_DATA_START + end % FIFO_SIZE;
			for (int i = 0; i < size; ++i)
				banks[i / FIFO_SIZE].mem[REG_FIFO_DATA_START + i % FIFO_SIZE] = i + 1;
			assert(!pmic_pon_log_probe(&pdev));
			struct pmic_pon_log_dev *pon = pdev.data;
			assert(pon->log_len == entries && messages == entries);
			for (int i = 0; i < entries; ++i) {
				u8 *bytes = (u8 *)&pon->log[i];

				for (int j = 0; j < 4; ++j) {
					int back = 4 * (entries - i) - j;
					assert(bytes[j] == (size + end - back) % size + 1);
				}
			}
			assert(!pmic_pon_log_remove(&pdev) && destroys == 1);
			release_all();
		}
	}
}

static void test_probe(void)
{
	int bad_counts[] = { 0, 257, -EPROBE_DEFER };

	for (int i = 0; i < ARRAY_SIZE(bad_counts); ++i) {
		reset();
		count = bad_counts[i];
		probe(count < 0 ? count : -EINVAL, 0);
		assert(!lookups);
	}
	for (int i = 1; i <= 3; ++i) {
		reset();
		alloc_fail = i;
		probe(-ENOMEM, 0);
	}
	for (int i = 1; i <= 2; ++i) {
		reset();
		legacy = true;
		get_fail = i;
		probe(-EPROBE_DEFER, 0);
		assert(lookups == i && !reads);
	}
	reset();
	legacy = true;
	indexed = false;
	count = 1;
	banks[0].mem[REG_SDAM_COUNT] = 0;
	probe(0, 1);
	assert(lookups == 1 && !messages);
	reset();
	banks[0].mem[REG_SDAM_COUNT] = 2;
	probe(-ENODEV, 0);
	reset();
	banks[0].mem[REG_PUSH_SDAM_NUM] = 2;
	probe(-EINVAL, 1);
	for (int i = 0; i < 2; ++i) {
		reset();
		banks[0].mem[REG_PUSH_PTR] = i ? 0xc0 : 0x4a;
		probe(-EINVAL, 1);
	}
	for (int i = 1; i <= 4; ++i) {
		reset();
		read_fail = i;
		probe(-EIO, i == 1 ? 0 : 1);
	}
	reset();
	read_fail = 5;
	read_err = -ETIMEDOUT;
	probe(-ETIMEDOUT, 1);
}

static void test_fault_policy(void)
{
	struct pmic_pon_log_entry fault = {
		.event = PMIC_PON_EVENT_FAULT_REASON_1_2, .data0 = 1,
	};

	for (int i = 0; i < 8; ++i) {
		reset();
		panic_flag = i & 1;
		ipc_fail = i & 2;
		/* The first full entry is two bytes past the two-bank push pointer. */
		memcpy(&banks[0].mem[REG_FIFO_DATA_START + 2], &fault, sizeof(fault));
		if (i & 4)
			read_fail = 5;
		probe(read_fail ? -EIO : 0, !ipc_fail);
		assert(panics == panic_flag && messages == !ipc_fail);
	}
	reset();
	panic_flag = true;
	fault.data0 = 0;
	fault.data1 = BIT(3) | BIT(6);
	memcpy(&banks[0].mem[REG_FIFO_DATA_START + 2], &fault, sizeof(fault));
	probe(0, 1);
	assert(!panics && messages == 1);
}

int main(void)
{
	test_reboot();
	test_fifo();
	test_ring_order();
	test_probe();
	test_fault_policy();
	puts("PASS reboot devres and commands, SDAM wrap/short reads, IPC cleanup and PMIC policy");
	return 0;
}
