// SPDX-License-Identifier: GPL-2.0-only
/* Xiaomi hardware-information sysfs and Qualcomm minidump interface. */
#include <linux/io.h>
#include <linux/kobject.h>
#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/sysfs.h>
#include <soc/qcom/minidump.h>

#define HWINFO_SIZE 4096
#define HWINFO_WRITE_MAX 255

static DEFINE_MUTEX(hwinfo_lock);
static char *hwinfo;
static size_t hwinfo_len;

static ssize_t hardw_info_show(struct kobject *kobj, struct kobj_attribute *attr,
			       char *buf)
{
	ssize_t len;

	mutex_lock(&hwinfo_lock);
	len = sysfs_emit(buf, "%s\n", hwinfo);
	mutex_unlock(&hwinfo_lock);
	return len;
}

static ssize_t hardw_info_store(struct kobject *kobj, struct kobj_attribute *attr,
				const char *buf, size_t count)
{
	size_t len = strnlen(buf, min_t(size_t, count, HWINFO_WRITE_MAX));
	ssize_t ret = count;

	if (!len)
		return -EINVAL;
	mutex_lock(&hwinfo_lock);
	if (len >= HWINFO_SIZE - hwinfo_len) {
		ret = -ENOSPC;
	} else {
		memcpy(hwinfo + hwinfo_len, buf, len);
		hwinfo_len += len;
		hwinfo[hwinfo_len] = '\0';
	}
	mutex_unlock(&hwinfo_lock);
	return ret;
}

static struct kobj_attribute hwinfo_attr =
	__ATTR(hardw_info, 0600, hardw_info_show, hardw_info_store);

static int __init hardwareinfo_init(void)
{
	struct md_region region = { .name = "HARDW_INFO", .size = HWINFO_SIZE };
	struct kobject *kobj;
	int ret;

	hwinfo = kzalloc(HWINFO_SIZE, GFP_KERNEL);
	if (!hwinfo)
		return -ENOMEM;
	kobj = kobject_create_and_add("hardware_info_to_dump", kernel_kobj);
	if (!kobj) {
		ret = -ENOMEM;
		goto free_info;
	}
	ret = sysfs_create_file(kobj, &hwinfo_attr.attr);
	if (ret)
		goto put_kobj;
	region.virt_addr = (uintptr_t)hwinfo;
	region.phys_addr = virt_to_phys(hwinfo);
	ret = msm_minidump_add_region(&region);
	if (ret >= 0)
		return 0;
	sysfs_remove_file(kobj, &hwinfo_attr.attr);
put_kobj:
	kobject_put(kobj);
free_info:
	kfree(hwinfo);
	return ret;
}
/* Minidump may queue the physical address before its backend is ready.
 * Keep the module and its buffer resident after successful registration.
 */
module_init(hardwareinfo_init);

MODULE_DESCRIPTION("Xiaomi hardware information for Qualcomm minidump");
MODULE_LICENSE("GPL");
