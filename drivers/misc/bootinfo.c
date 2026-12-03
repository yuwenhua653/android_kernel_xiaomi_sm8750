// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (C) 2011 Xiaomi Ltd.
 * Qualcomm PMIC boot reasons from MiCode/Xiaomi_Kernel_OpenSource,
 * breeze-u-oss drivers/misc/bootinfo.c (ca8a838ce20b) and
 * sunstone-u-oss arch/arm64/include/asm/bootinfo.h (d68289b3e7d7).
 */
#include <linux/bitops.h>
#include <linux/ctype.h>
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/sysfs.h>

#define REASON_LEN 64

enum { PU_HWRST, PU_SMPL, PU_RTC, PU_DC, PU_USB, PU_PON1, PU_CABLE, PU_KEYPAD, PU_WARM };
enum { PD_SOFT, PD_PS_HOLD, PD_WDOG, PD_GP1, PD_GP2, PD_KEY_RESIN, PD_RESIN, PD_KEYPAD };
enum { RST_WDOG, RST_PANIC, RST_NORMAL, RST_OTHER, RST_ENFORCE, RST_LOG, RST_CLEAR, RST_FASTBOOT };

static const char * const reset_names[] = {
	[RST_WDOG] = "wdog", [RST_PANIC] = "kpanic", [RST_NORMAL] = "reboot",
	[RST_OTHER] = "other", [RST_ENFORCE] = "dm_verity_enforcing",
	[RST_LOG] = "dm_verity_logging", [RST_CLEAR] = "dm_verity_keysclear",
};

static const char * const down_names[] = {
	[PD_SOFT] = "soft", [PD_PS_HOLD] = "ps_hold", [PD_WDOG] = "pmic_wd",
	[PD_GP1] = "gp2", [PD_GP2] = "gp1", [PD_KEY_RESIN] = "kpd_and_resin",
	[PD_RESIN] = "resin", [PD_KEYPAD] = "long_power_key",
};

static char powerup_param[REASON_LEN];
static char powerdown_param[REASON_LEN];
module_param_string(pureason, powerup_param, sizeof(powerup_param), 0644);
module_param_string(pdreason, powerdown_param, sizeof(powerdown_param), 0644);

static struct kobject *bootinfo_kobj;
static char current_powerup[REASON_LEN];
static u32 powerup, powerdown;

static const char *decode_powerup(u32 up, u32 down)
{
	u32 reset = up >> 16;

	if (reset && ((up & BIT(PU_WARM)) ||
	    ((up & BIT(PU_HWRST)) && (down & BIT(PD_PS_HOLD))))) {
		unsigned int bit = __ffs(reset);

		if (bit == RST_FASTBOOT)
			bit = RST_NORMAL;
		if (bit < ARRAY_SIZE(reset_names))
			return reset_names[bit];
	}

	if (down & BIT(PD_KEYPAD))
		return "long_power_key";
	if (up & BIT(PU_HWRST))
		return "hw_reset";
	if (up & BIT(PU_SMPL))
		return "smpl";
	if (up & BIT(PU_RTC))
		return "rtc";
	if (up & BIT(PU_USB))
		return "usb_chg";
	if (up & BIT(PU_DC))
		return "dc_chg";
	if (up & BIT(PU_KEYPAD))
		return "keypad";
	if (up & BIT(PU_PON1))
		return "pon1";
	return "unknown reboot";
}

/* Keep the previously parsed number when a writable parameter is malformed. */
static u32 parsed_reason(const char *param, u32 *last)
{
	u32 value;

	if (!kstrtou32(param, 16, &value))
		*last = value;
	return *last;
}

static ssize_t powerup_reason_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	ssize_t len;

	kernel_param_lock(THIS_MODULE);
	if (!current_powerup[0]) {
		parsed_reason(powerup_param, &powerup);
		parsed_reason(powerdown_param, &powerdown);
		strscpy(current_powerup, decode_powerup(powerup, powerdown), sizeof(current_powerup));
	}
	len = sysfs_emit(buf, "%s\n", current_powerup);
	kernel_param_unlock(THIS_MODULE);
	return len;
}

static ssize_t powerup_reason_store(struct kobject *kobj, struct kobj_attribute *attr,
				    const char *buf, size_t count)
{
	size_t start = 0, end, len;

	while (start < count && isspace(buf[start]))
		start++;
	end = start;
	while (end < count && buf[end] && !isspace(buf[end]))
		end++;
	len = end - start;
	if (len >= sizeof(current_powerup))
		return -E2BIG;
	if (len) {
		kernel_param_lock(THIS_MODULE);
		memcpy(current_powerup, buf + start, len);
		current_powerup[len] = '\0';
		kernel_param_unlock(THIS_MODULE);
	}
	return count;
}

static ssize_t poweroff_reason_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	const char *name = "unknown reboot";
	u32 reason;

	kernel_param_lock(THIS_MODULE);
	reason = parsed_reason(powerdown_param, &powerdown);
	kernel_param_unlock(THIS_MODULE);
	if (reason && __ffs(reason) < ARRAY_SIZE(down_names))
		name = down_names[__ffs(reason)];
	return sysfs_emit(buf, "%s\n", name);
}

static ssize_t powerup_reason_details_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	u32 reason;

	kernel_param_lock(THIS_MODULE);
	reason = parsed_reason(powerup_param, &powerup);
	kernel_param_unlock(THIS_MODULE);
	return sysfs_emit(buf, "0x%x\n", reason);
}

static ssize_t poweroff_reason_details_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	u32 reason;

	kernel_param_lock(THIS_MODULE);
	reason = parsed_reason(powerdown_param, &powerdown);
	kernel_param_unlock(THIS_MODULE);
	return sysfs_emit(buf, "0x%x\n", reason);
}

/* OS4 exposes all four as 0644. Only powerup_reason implements store. */
static struct kobj_attribute up_attr =
	__ATTR(powerup_reason, 0644, powerup_reason_show, powerup_reason_store);
static struct kobj_attribute up_details_attr =
	__ATTR(powerup_reason_details, 0644, powerup_reason_details_show, NULL);
static struct kobj_attribute off_attr =
	__ATTR(poweroff_reason, 0644, poweroff_reason_show, NULL);
static struct kobj_attribute off_details_attr =
	__ATTR(poweroff_reason_details, 0644, poweroff_reason_details_show, NULL);
static struct attribute *bootinfo_attrs[] = {
	&up_attr.attr, &up_details_attr.attr, &off_attr.attr, &off_details_attr.attr, NULL,
};
static const struct attribute_group bootinfo_group = { .attrs = bootinfo_attrs };

static int __init bootinfo_init(void)
{
	int ret;

	bootinfo_kobj = kobject_create_and_add("bootinfo", NULL);
	if (!bootinfo_kobj)
		return -ENOMEM;
	ret = sysfs_create_group(bootinfo_kobj, &bootinfo_group);
	if (ret)
		kobject_put(bootinfo_kobj);
	return ret;
}

static void __exit bootinfo_exit(void)
{
	sysfs_remove_group(bootinfo_kobj, &bootinfo_group);
	kobject_put(bootinfo_kobj);
}

module_init(bootinfo_init);
module_exit(bootinfo_exit);
MODULE_LICENSE("GPL");
