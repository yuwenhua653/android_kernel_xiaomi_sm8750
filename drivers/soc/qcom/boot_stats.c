// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2013-2019, 2021 The Linux Foundation. All rights reserved.
 * Copyright (c) 2022-2023 Qualcomm Innovation Center, Inc. All rights reserved.
 */

#include <linux/kernel.h>
#include <linux/err.h>
#include <linux/io.h>
#include <linux/init.h>
#include <linux/delay.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/clk.h>
#include <linux/cpu.h>
#include <linux/sched.h>
#include <linux/of.h>
#include <linux/of_address.h>

struct boot_stats {
	uint32_t bootloader_start;
	uint32_t bootloader_end;
	uint32_t bootloader_load_boot_start;
	uint32_t bootloader_load_boot_end;
	uint32_t bootloader_load_vendor_boot_start;
	uint32_t bootloader_load_vendor_boot_end;
	uint32_t bootloader_load_init_boot_start;
	uint32_t bootloader_load_init_boot_end;
} __packed;

static void __iomem *mpm_counter_base;
static uint32_t mpm_counter_freq;
static struct boot_stats __iomem *boot_stats;

static int __init mpm_parse_dt(void)
{
	struct device_node *imem, *mpm;
	struct resource res;
	int ret = -ENODEV;

	imem = of_find_compatible_node(NULL, NULL, "qcom,msm-imem-boot_stats");
	if (!imem)
		return -ENODEV;
	mpm = of_find_compatible_node(NULL, NULL, "qcom,mpm2-sleep-counter");
	if (!mpm || !of_device_is_available(imem) || !of_device_is_available(mpm))
		goto put;

	/* Validate both windows before mapping either. Only the first four
	 * IMEM words are read, even on older layouts without vendor_boot.
	 */
	ret = -EINVAL;
	if (of_address_to_resource(imem, 0, &res) ||
	    !IS_ALIGNED(res.start, sizeof(u32)) ||
	    resource_size(&res) < offsetofend(struct boot_stats, bootloader_load_boot_end) ||
	    of_address_to_resource(mpm, 0, &res) ||
	    !IS_ALIGNED(res.start, sizeof(u32)) || resource_size(&res) < sizeof(u32) ||
	    of_property_read_u32(mpm, "clock-frequency", &mpm_counter_freq) ||
	    !mpm_counter_freq)
		goto put;

	ret = -ENOMEM;
	boot_stats = of_iomap(imem, 0);
	if (!boot_stats)
		goto put;
	mpm_counter_base = of_iomap(mpm, 0);
	if (!mpm_counter_base) {
		iounmap(boot_stats);
		goto put;
	}
	ret = 0;
put:
	of_node_put(mpm);
	of_node_put(imem);
	return ret;
}

static void print_boot_stats(void)
{
	pr_info("KPI: Bootloader start count = %u\n",
		readl_relaxed(&boot_stats->bootloader_start));
	pr_info("KPI: Bootloader end count = %u\n",
		readl_relaxed(&boot_stats->bootloader_end));
	pr_info("KPI: Bootloader load kernel count = %u\n",
		readl_relaxed(&boot_stats->bootloader_load_boot_end) -
		readl_relaxed(&boot_stats->bootloader_load_boot_start));
	pr_info("KPI: Kernel MPM timestamp = %u\n",
		readl_relaxed(mpm_counter_base));
	pr_info("KPI: Kernel MPM Clock frequency = %u\n",
		mpm_counter_freq);
}

static int __init boot_stats_init(void)
{
	int ret;

	ret = mpm_parse_dt();
	if (ret < 0)
		return ret;

	print_boot_stats();
	iounmap(boot_stats);
	iounmap(mpm_counter_base);

	return 0;
}
module_init(boot_stats_init);

static void __exit boot_stats_exit(void)
{
}
module_exit(boot_stats_exit)

MODULE_DESCRIPTION("MSM boot stats info driver");
MODULE_LICENSE("GPL");
