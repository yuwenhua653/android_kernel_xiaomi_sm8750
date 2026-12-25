// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2011, 2014-2016, 2018, 2020-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) 2022-2023, Qualcomm Innovation Center, Inc. All rights reserved.
 */

#include <linux/bitmap.h>
#include <linux/cpuidle.h>
#include <linux/cpumask.h>
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/mutex.h>
#include <linux/init.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/syscore_ops.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/irqchip/arm-gic-v3.h>
#include <trace/hooks/cpuidle_psci.h>

/* Preserve the original exclusive upper bound for reported interrupts. */
#define GIC_IRQ_LIMIT	1023U
#define GIC_BANK_BITS	32U
#define GIC_BANKS	DIV_ROUND_UP(GIC_IRQ_LIMIT, GIC_BANK_BITS)
#define GICD_MIN_SIZE	(GICD_ISPENDR + GIC_BANKS * sizeof(u32))

/* The syscore callback has no private data, so only one GICD can own it. */
static DEFINE_MUTEX(gic_owner_lock);
static struct platform_device *gic_owner;
static void __iomem *base;
static int msm_show_resume_irq_mask;
module_param_named(debug_mask, msm_show_resume_irq_mask, int, 0664);

static void msm_show_resume_irqs(void)
{
	DECLARE_BITMAP(pending, GIC_BANKS * GIC_BANK_BITS) = {};
	unsigned int i, gic_line_nr;
	u32 typer, enabled, status;

	if (!READ_ONCE(msm_show_resume_irq_mask))
		return;

	typer = readl_relaxed(base + GICD_TYPER);
	gic_line_nr = min(GICD_TYPER_SPIS(typer), GIC_IRQ_LIMIT);

	/* Snapshot the SPI banks before printing any interrupts. */
	for (i = 1; i * GIC_BANK_BITS < gic_line_nr; i++) {
		enabled = readl_relaxed(base + GICD_ICENABLER + i * sizeof(u32));
		status = readl_relaxed(base + GICD_ISPENDR + i * sizeof(u32));
		bitmap_write(pending, status & enabled, i * GIC_BANK_BITS, GIC_BANK_BITS);
	}

	for_each_set_bit(i, pending, gic_line_nr)
		pr_warn("%s: HWIRQ %u\n", __func__, i);
}

static cpumask_t idle_cpus;
static atomic_t cpus_in_s2idle;

static void gic_s2idle_enter(void *unused, struct cpuidle_device *dev, bool s2idle)
{
	if (s2idle && !cpumask_test_and_set_cpu(dev->cpu, &idle_cpus))
		atomic_inc(&cpus_in_s2idle);
}

static void gic_s2idle_exit(void *unused, struct cpuidle_device *dev, bool s2idle)
{
	if (!s2idle || !cpumask_test_and_clear_cpu(dev->cpu, &idle_cpus))
		return;

	if (atomic_fetch_dec(&cpus_in_s2idle) == num_online_cpus())
		msm_show_resume_irqs();
}

static struct syscore_ops gic_syscore_ops = {
	.resume = msm_show_resume_irqs,
};

static int msm_show_resume_probe(struct platform_device *pdev)
{
	struct resource *res;
	int ret;

	/* The GIC driver shares this range. Do not request it exclusively. */
	res = platform_get_resource(pdev, IORESOURCE_MEM, 0);
	if (!res || res->end < res->start || !IS_ALIGNED(res->start, sizeof(u32)) ||
	    resource_size(res) < GICD_MIN_SIZE)
		return -EINVAL;

	mutex_lock(&gic_owner_lock);
	if (gic_owner) {
		ret = -EBUSY;
		goto unlock;
	}

	base = of_iomap(pdev->dev.of_node, 0);
	if (!base) {
		pr_err("%pOF: unable to map GICD registers\n", pdev->dev.of_node);
		ret = -ENXIO;
		goto unlock;
	}

	/* Install exit first. Ignore exits for CPUs whose entry was not observed. */
	ret = register_trace_prio_android_vh_cpuidle_psci_exit(gic_s2idle_exit, NULL, INT_MAX);
	if (ret)
		goto unmap;
	ret = register_trace_prio_android_vh_cpuidle_psci_enter(gic_s2idle_enter, NULL, INT_MAX);
	if (ret)
		goto unregister_exit;

	register_syscore_ops(&gic_syscore_ops);
	gic_owner = pdev;
	mutex_unlock(&gic_owner_lock);
	return 0;

unregister_exit:
	unregister_trace_android_vh_cpuidle_psci_exit(gic_s2idle_exit, NULL);
	tracepoint_synchronize_unregister();
unmap:
	iounmap(base);
	base = NULL;
unlock:
	mutex_unlock(&gic_owner_lock);
	return ret;
}

static int msm_show_resume_remove(struct platform_device *pdev)
{
	mutex_lock(&gic_owner_lock);
	if (gic_owner == pdev) {
		unregister_syscore_ops(&gic_syscore_ops);
		unregister_trace_android_vh_cpuidle_psci_enter(gic_s2idle_enter, NULL);
		unregister_trace_android_vh_cpuidle_psci_exit(gic_s2idle_exit, NULL);
		tracepoint_synchronize_unregister();
		cpumask_clear(&idle_cpus);
		atomic_set(&cpus_in_s2idle, 0);
		iounmap(base);
		base = NULL;
		gic_owner = NULL;
	}
	mutex_unlock(&gic_owner_lock);
	return 0;
}

static const struct of_device_id msm_show_resume_match_table[] = {
	{ .compatible = "qcom,show-resume-irqs" },
	{ }
};
MODULE_DEVICE_TABLE(of, msm_show_resume_match_table);

static struct platform_driver msm_show_resume_dev_driver = {
	.probe  = msm_show_resume_probe,
	.remove = msm_show_resume_remove,
	.driver = {
		.name = "show-resume-irqs",
		.of_match_table = msm_show_resume_match_table,
	},
};
module_platform_driver(msm_show_resume_dev_driver);

MODULE_DESCRIPTION("Qualcomm Technologies, Inc. MSM Show resume IRQ");
MODULE_LICENSE("GPL");
