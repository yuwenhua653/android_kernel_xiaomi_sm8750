// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/types.h>
#define __init
#define MODULE_DESCRIPTION(s)
#define MODULE_LICENSE(s)
#define module_init(f)
#define GFP_KERNEL 0
#define __ATTR(name, mode, show, store) { .attr = mode }
#define DEFINE_MUTEX(name) int name
#define min_t(t, a, b) ((t)(a) < (t)(b) ? (t)(a) : (t)(b))
struct kobject { int state; };
struct kobj_attribute { int attr; };
struct md_region { char name[13]; size_t size; uintptr_t virt_addr, phys_addr; };
static struct kobject root;
static struct kobject *kernel_kobj = &root;
static int failure, objects, attributes, buffers;
static void mutex_lock(int *m) { assert(!*m); *m = 1; }
static void mutex_unlock(int *m) { assert(*m); *m = 0; }
static void *kzalloc(size_t n, int flags)
{
	if (failure == 1)
		return NULL;
	buffers++;
	return calloc(1, n);
}
static void kfree(void *p) { assert(buffers > 0); buffers--; free(p); }
static struct kobject *kobject_create_and_add(const char *name, struct kobject *parent)
{
	assert(!strcmp(name, "hardware_info_to_dump") && parent == &root);
	if (failure == 2)
		return NULL;
	objects++;
	return &root;
}
static void kobject_put(struct kobject *obj) { assert(objects == 1); objects--; }
static int sysfs_create_file(struct kobject *obj, int *attr)
{
	assert(*attr == 0600);
	if (failure == 3)
		return -EEXIST;
	attributes++;
	return 0;
}
static void sysfs_remove_file(struct kobject *obj, int *attr)
{
	assert(attributes == 1);
	attributes--;
}
#define virt_to_phys(p) ((uintptr_t)(p))
static int msm_minidump_add_region(const struct md_region *r)
{
	assert(!strcmp(r->name, "HARDW_INFO") && r->size == 4096 && r->virt_addr &&
	       r->virt_addr == r->phys_addr && attributes == 1 && buffers == 1);
	return failure == 4 ? -ENOMEM : 7;
}
static int sysfs_emit(char *buf, const char *fmt, const char *info)
{
	int n = snprintf(buf, 4096, fmt, info);
	return n < 4096 ? n : 4095;
}
#include "hardwareinfo.c"

int main(void)
{
	char input[400], output[4096];
	int i;

	for (failure = 1; failure <= 4; failure++) {
		assert(hardwareinfo_init() < 0);
		assert(!objects && !attributes && !buffers);
	}
	failure = 0;
	assert(hardwareinfo_init() == 0);
	assert(hardw_info_store(NULL, NULL, "", 0) == -EINVAL);
	memset(input, 'A', sizeof(input));
	assert(hardw_info_store(NULL, NULL, input, sizeof(input)) == sizeof(input));
	assert(hardw_info_show(NULL, NULL, output) == 256 && output[255] == '\n');
	for (i = 1; i < 16; i++)
		assert(hardw_info_store(NULL, NULL, input, 255) == 255);
	assert(hardw_info_store(NULL, NULL, input, 16) == -ENOSPC);
	assert(hardw_info_store(NULL, NULL, input, 15) == 15);
	assert(hwinfo_len == HWINFO_SIZE - 1 && !hwinfo[hwinfo_len]);
	assert(hardw_info_store(NULL, NULL, "x", 1) == -ENOSPC);
	assert(hardw_info_show(NULL, NULL, output) == 4095);
	return 0;
}
