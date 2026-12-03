// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>

typedef uint32_t u32;
#define BIT(n) (1U << (n))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define __ffs(x) ((unsigned int)__builtin_ctz(x))
#define THIS_MODULE NULL
#define __init
#define __exit
#define module_init(fn)
#define module_exit(fn)
#define MODULE_LICENSE(text)
#define module_param_string(name, var, size, mode) _Static_assert(size == 64 && mode == 0644, #name)
#define sysfs_emit(buf, ...) snprintf(buf, 4096, __VA_ARGS__)
#define strscpy(dst, src, size) snprintf(dst, size, "%s", src)
struct kobject { int value; };
struct attribute { const char *name; unsigned int mode; };
struct attribute_group { struct attribute **attrs; };
struct kobj_attribute {
	struct attribute attr;
	ssize_t (*show)(struct kobject *, struct kobj_attribute *, char *);
	ssize_t (*store)(struct kobject *, struct kobj_attribute *, const char *, size_t);
};
#define __ATTR(name, mode, show, store) { { #name, mode }, show, store }
static int locks, allocations, create_error, group_error, groups;
static struct kobject object;
static void kernel_param_lock(void *m) { assert(!locks++); }
static void kernel_param_unlock(void *m) { assert(locks-- == 1); }
static int kstrtou32(const char *s, int base, u32 *out)
{
	char *end;
	unsigned long value = strtoul(s, &end, base);

	assert(locks);
	if (end == s || (*end && strcmp(end, "\n")) || value > UINT32_MAX)
		return -EINVAL;
	*out = value;
	return 0;
}
static struct kobject *kobject_create_and_add(const char *name, struct kobject *parent)
{
	assert(!strcmp(name, "bootinfo") && !parent && !allocations);
	if (create_error)
		return NULL;
	allocations++;
	return &object;
}
static void kobject_put(struct kobject *o) { assert(o == &object && !groups && allocations-- == 1); }
static int sysfs_create_group(struct kobject *o, const struct attribute_group *g)
{
	assert(o == &object && !groups && g->attrs[0] && !g->attrs[4]);
	if (!group_error)
		groups++;
	return group_error;
}
static void sysfs_remove_group(struct kobject *o, const struct attribute_group *g)
{
	assert(o == &object && groups-- == 1);
}
#include "bootinfo_under_test.inc"

int main(void)
{
	static const char * const up[] = { "hw_reset", "smpl", "rtc", "dc_chg", "usb_chg",
		"pon1", "unknown reboot", "keypad", "unknown reboot" };
	static const char * const down[] = { "soft", "ps_hold", "pmic_wd", "gp2", "gp1",
		"kpd_and_resin", "resin", "long_power_key" };
	static const char * const reset[] = { "wdog", "kpanic", "reboot", "other",
		"dm_verity_enforcing", "dm_verity_logging", "dm_verity_keysclear", "reboot" };
	char buf[4096], token[64];

	for (size_t i = 0; i < ARRAY_SIZE(up); i++)
		assert(!strcmp(decode_powerup(BIT(i), 0), up[i]));
	for (size_t i = 0; i < ARRAY_SIZE(reset); i++) {
		assert(!strcmp(decode_powerup(BIT(i + 16) | BIT(PU_WARM), 0), reset[i]));
		assert(!strcmp(decode_powerup(BIT(i + 16) | BIT(PU_HWRST), BIT(PD_PS_HOLD)), reset[i]));
	}
	for (size_t i = 0; i < ARRAY_SIZE(down); i++) {
		snprintf(powerdown_param, 64, "%x", BIT(i));
		poweroff_reason_show(NULL, NULL, buf);
		assert(strlen(buf) == strlen(down[i]) + 1 && !strncmp(buf, down[i], strlen(down[i])));
	}
	assert(!strcmp(decode_powerup(BIT(PU_USB) | BIT(PU_RTC), 0), "rtc"));
	assert(!strcmp(decode_powerup(BIT(PU_HWRST), BIT(PD_KEYPAD)), "long_power_key"));
	strcpy(powerup_param, "800100");
	strcpy(powerdown_param, "0");
	assert(powerup_reason_show(NULL, NULL, buf) == 7 && !strcmp(buf, "reboot\n"));
	strcpy(powerup_param, "ffffffff");
	assert(powerup_reason_details_show(NULL, NULL, buf) == 11 && !strcmp(buf, "0xffffffff\n"));
	strcpy(powerup_param, "bad-hex");
	assert(powerup_reason_details_show(NULL, NULL, buf) == 11 && !strcmp(buf, "0xffffffff\n"));
	assert(powerup_reason_show(NULL, NULL, buf) == 7 && !strcmp(buf, "reboot\n"));
	assert(powerup_reason_store(NULL, NULL, "  custom reason\n", 16) == 16);
	assert(powerup_reason_show(NULL, NULL, buf) == 7 && !strcmp(buf, "custom\n"));
	memset(token, 'a', sizeof(token));
	assert(powerup_reason_store(NULL, NULL, token, 64) == -E2BIG);
	assert(powerup_reason_store(NULL, NULL, " \n", 2) == 2);
	assert(powerup_reason_show(NULL, NULL, buf) == 7 && !strcmp(buf, "custom\n"));
	assert(powerup_reason_store(NULL, NULL, token, 63) == 63);
	assert(powerup_reason_show(NULL, NULL, buf) == 64 && buf[63] == '\n');
	create_error = 1;
	assert(bootinfo_init() == -ENOMEM && !allocations);
	create_error = 0;
	group_error = -EIO;
	assert(bootinfo_init() == -EIO && !allocations);
	group_error = 0;
	assert(!bootinfo_init() && allocations == 1 && groups == 1);
	assert(!strcmp(up_attr.attr.name, "powerup_reason") && up_attr.store);
	assert(!strcmp(up_details_attr.attr.name, "powerup_reason_details") && !up_details_attr.store);
	assert(!strcmp(off_attr.attr.name, "poweroff_reason") && !off_attr.store);
	assert(!strcmp(off_details_attr.attr.name, "poweroff_reason_details") && !off_details_attr.store);
	for (size_t i = 0; i < 4; i++)
		assert(bootinfo_attrs[i]->mode == 0644);
	bootinfo_exit();
	assert(!allocations && !groups && !locks);
}
