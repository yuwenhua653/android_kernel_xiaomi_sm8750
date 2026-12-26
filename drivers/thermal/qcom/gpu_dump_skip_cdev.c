// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2023-2024, Qualcomm Innovation Center, Inc. All rights reserved.
 */

#include <linux/module.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/slab.h>
#include <linux/thermal.h>
#include <linux/nvmem-consumer.h>
#include <linux/of_address.h>
#include <linux/io.h>

#define GPU_DUMP_SKIP_CDEV_NAME "gpu-dump-skip-cdev"
#define GPU_DUMP_SKIP_MAX_LVL   1

struct gpu_dump_skip_cdev {
	struct mutex lock;
	struct nvmem_cell *cell;
	struct device_node *np;
	u8 state;
};

static int gpu_dump_skip_set_state(struct thermal_cooling_device *cdev,
				   unsigned long state)
{
	struct gpu_dump_skip_cdev *skip = cdev->devdata;
	void __iomem *addr;
	int ret = 0;
	u8 value;

	if (state > GPU_DUMP_SKIP_MAX_LVL)
		return -EINVAL;

	mutex_lock(&skip->lock);
	if (skip->state == state)
		goto unlock;

	/* Map IMEM first so an unavailable mapping cannot change SDAM. */
	addr = of_iomap(skip->np, 0);
	if (!addr) {
		ret = -ENOMEM;
		goto unlock;
	}

	value = state;
	ret = nvmem_cell_write(skip->cell, &value, sizeof(value));
	if (ret == sizeof(value)) {
		__raw_writel(state, addr);
		skip->state = state;
		ret = 0;
	} else if (ret >= 0) {
		ret = -EIO;
	}
	iounmap(addr);
unlock:
	mutex_unlock(&skip->lock);
	return ret;
}

static int gpu_dump_skip_get_state(struct thermal_cooling_device *cdev,
				   unsigned long *state)
{
	struct gpu_dump_skip_cdev *skip = cdev->devdata;

	/* The thermal sysfs read path does not hold cdev->lock. */
	mutex_lock(&skip->lock);
	*state = skip->state ? GPU_DUMP_SKIP_MAX_LVL : 0;
	mutex_unlock(&skip->lock);

	return 0;
}

static int gpu_dump_skip_get_max_state(struct thermal_cooling_device *cdev,
				       unsigned long *state)
{
	*state = GPU_DUMP_SKIP_MAX_LVL;
	return 0;
}

static const struct thermal_cooling_device_ops gpu_dump_skip_ops = {
	.set_cur_state = gpu_dump_skip_set_state,
	.get_cur_state = gpu_dump_skip_get_state,
	.get_max_state = gpu_dump_skip_get_max_state,
};

static void gpu_dump_skip_put_node(void *data)
{
	of_node_put(data);
}

static int gpu_dump_skip_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct thermal_cooling_device *cdev;
	struct gpu_dump_skip_cdev *skip;
	struct resource res;
	const char *name;
	int ret;

	ret = of_property_read_string(dev->of_node, "nvmem-cell-names", &name);
	if (ret) {
		pr_debug("Reset thermal flag sdam not available\n");
		return 0;
	}

	skip = devm_kzalloc(dev, sizeof(*skip), GFP_KERNEL);
	if (!skip)
		return -ENOMEM;

	skip->cell = devm_nvmem_cell_get(dev, name);
	if (IS_ERR(skip->cell))
		return dev_err_probe(dev, PTR_ERR(skip->cell), "failed to get nvmem cell %s\n",
				     name);

	skip->np = of_find_compatible_node(NULL, NULL, "qcom,msm-imem-gpu-dump-skip");
	if (!skip->np)
		return -ENOENT;

	ret = devm_add_action_or_reset(dev, gpu_dump_skip_put_node, skip->np);
	if (ret)
		return ret;
	if (!of_device_is_available(skip->np))
		return -ENODEV;
	ret = of_address_to_resource(skip->np, 0, &res);
	if (ret)
		return ret;
	if (!IS_ALIGNED(res.start, sizeof(u32)) || resource_size(&res) < sizeof(u32))
		return -EINVAL;

	/* Register last so devres drains callbacks before releasing either target. */
	mutex_init(&skip->lock);
	skip->state = GPU_DUMP_SKIP_MAX_LVL + 1;
	cdev = devm_thermal_of_cooling_device_register(dev, dev->of_node,
						      GPU_DUMP_SKIP_CDEV_NAME, skip,
						      &gpu_dump_skip_ops);
	return PTR_ERR_OR_ZERO(cdev);
}

static const struct of_device_id gpu_dump_skip_match[] = {
	{ .compatible = "qcom,gpu-dump-skip-cdev", },
	{},
};

static struct platform_driver gpu_dump_skip_driver = {
	.probe		= gpu_dump_skip_probe,
	.driver		= {
		.name = KBUILD_MODNAME,
		.of_match_table = gpu_dump_skip_match,
	},
};
module_platform_driver(gpu_dump_skip_driver);
MODULE_LICENSE("GPL");
