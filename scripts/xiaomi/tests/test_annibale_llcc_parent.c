// SPDX-License-Identifier: GPL-2.0-only
/* Host fixture for OF children and the separately registered EDAC device. */
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

struct device { void *data, *of_node; };
struct platform_device { struct device dev; };
static struct platform_device edac;
static int controller, *drv_data;
static bool fail_registration, fail_action, fail_populate, edac_live, of_live;
static void (*release)(void *);
static int registrations, releases, depopulations;

#define dev_err(...) ((void)0)
#define IS_ERR(p) ((uintptr_t)(p) >= (uintptr_t)-4095)
#define ERR_PTR(e) ((void *)(intptr_t)(e))
#define platform_set_drvdata(p, ptr) ((p)->dev.data = (ptr))

static struct platform_device *platform_device_register_data(struct device *parent,
					const char *name, int id, void *data, size_t size)
{
	assert(!strcmp(name, "qcom_llcc_edac") && id == -1 && data == drv_data);
	assert(parent->data == data && size == sizeof(controller) && !edac_live);
	registrations++;
	if (fail_registration)
		return ERR_PTR(-EIO);
	edac_live = true;
	return &edac;
}

static void platform_device_unregister(struct platform_device *child)
{
	assert(child == &edac && edac_live);
	edac_live = false;
	releases++;
}

static int devm_add_action_or_reset(struct device *dev, void (*fn)(void *), void *data)
{
	assert(!release && edac_live && data == &edac);
	if (fail_action) {
		fn(data);
		return -ENOMEM;
	}
	release = fn;
	return 0;
}

static int of_platform_populate(void *node, void *matches, void *lookup, struct device *dev)
{
	assert(!of_live && dev->data == drv_data && node == dev->of_node);
	of_live = true;
	return fail_populate ? -EIO : 0;
}

static void of_platform_depopulate(struct device *dev)
{
	assert(drv_data == &controller && dev->data == drv_data);
	if (of_live)
		depopulations++;
	of_live = false;
}

/* DRIVER */

int main(void)
{
	int scenario;

	for (scenario = 0; scenario < 16; scenario++) {
		struct platform_device parent = { .dev.data = &controller };
		bool no_edac = scenario & 1;

		fail_registration = scenario & 2;
		fail_action = scenario & 4;
		fail_populate = scenario & 8;
		registrations = releases = depopulations = 0;
		drv_data = &controller;
		qcom_llcc_register_children(&parent.dev, no_edac);
		assert(registrations == (int)!no_edac);
		assert(edac_live == (!no_edac && !fail_registration && !fail_action));
		assert(of_live == !fail_populate);
		assert(!qcom_llcc_remove(&parent));
		assert(!parent.dev.data && IS_ERR(drv_data) && !of_live);
		assert(depopulations == 1);
		/* Device resource release runs after the parent's remove callback. */
		if (release)
			release(&edac);
		release = NULL;
		assert(!edac_live && releases == (int)(!no_edac && !fail_registration));
	}
	puts("LLCC parent child registration and 16 rollback combinations passed");
	return 0;
}
