// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2014-2022,2024 Qualcomm Innovation Center, Inc. All rights reserved.
 */
#include <linux/module.h>
#include <linux/suspend.h>
#include <linux/platform_device.h>
#include <linux/soc/qcom/smem_state.h>
#include <linux/interrupt.h>
#include <linux/irqreturn.h>
#include <linux/of_irq.h>
#include <linux/of.h>
#include <linux/pm_wakeup.h>

#define PROC_AWAKE_ID 12 /* 12th bit */
#define AWAKE_BIT BIT(PROC_AWAKE_ID)

struct sleepstate {
	struct qcom_smem_state *state;
	struct wakeup_source *ws;
	struct notifier_block pm_nb;
};

static int sleepstate_pm_notifier(struct notifier_block *nb,
				  unsigned long event, void *unused)
{
	struct sleepstate *sl = container_of(nb, struct sleepstate, pm_nb);

	switch (event) {
	case PM_SUSPEND_PREPARE:
		qcom_smem_state_update_bits(sl->state, AWAKE_BIT, 0);
		break;

	case PM_POST_SUSPEND:
		qcom_smem_state_update_bits(sl->state, AWAKE_BIT, AWAKE_BIT);
		break;
	}

	return NOTIFY_DONE;
}

static irqreturn_t smp2p_sleepstate_handler(int irq, void *ctxt)
{
	struct sleepstate *sl = ctxt;

	__pm_wakeup_event(sl->ws, 200);
	return IRQ_HANDLED;
}

static void sleepstate_unregister_ws(void *data)
{
	wakeup_source_unregister(data);
}

static void sleepstate_unregister_pm(void *data)
{
	unregister_pm_notifier(data);
}

static int smp2p_sleepstate_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct sleepstate *sl;
	unsigned int bit;
	int ret, irq;

	irq = of_irq_get_byname(dev->of_node, "smp2p-sleepstate-in");
	if (irq <= 0)
		return dev_err_probe(dev, irq ?: -EINVAL, "missing sleepstate IRQ\n");

	sl = devm_kzalloc(dev, sizeof(*sl), GFP_KERNEL);
	if (!sl)
		return -ENOMEM;
	sl->state = devm_qcom_smem_state_get(dev, NULL, &bit);
	if (IS_ERR(sl->state))
		return PTR_ERR(sl->state);

	/* Reverse devres order stops the notifier and IRQ before their targets. */
	sl->ws = wakeup_source_register(dev, "smp2p-sleepstate");
	if (!sl->ws)
		return -ENOMEM;
	ret = devm_add_action_or_reset(dev, sleepstate_unregister_ws, sl->ws);
	if (ret)
		return ret;

	ret = devm_request_threaded_irq(dev, irq, NULL, smp2p_sleepstate_handler,
					IRQF_ONESHOT | IRQF_TRIGGER_RISING |
					IRQF_TRIGGER_FALLING | IRQF_NO_SUSPEND,
					"smp2p_sleepstate", sl);
	if (ret)
		return dev_err_probe(dev, ret, "failed to request sleepstate IRQ\n");

	sl->pm_nb.notifier_call = sleepstate_pm_notifier;
	sl->pm_nb.priority = INT_MAX;
	ret = register_pm_notifier(&sl->pm_nb);
	if (ret)
		return ret;
	ret = devm_add_action_or_reset(dev, sleepstate_unregister_pm, &sl->pm_nb);
	if (ret)
		return ret;

	/* The peer protocol uses bit 12 independently of the DT selector. */
	return qcom_smem_state_update_bits(sl->state, AWAKE_BIT, AWAKE_BIT);
}

static const struct of_device_id smp2p_slst_match_table[] = {
	{.compatible = "qcom,smp2p-sleepstate"},
	{},
};

static struct platform_driver smp2p_sleepstate_driver = {
	.probe = smp2p_sleepstate_probe,
	.driver = {
		.name = "smp2p_sleepstate",
		.of_match_table = smp2p_slst_match_table,
	},
};

module_platform_driver(smp2p_sleepstate_driver);
MODULE_DESCRIPTION("SMP2P SLEEP STATE");
MODULE_LICENSE("GPL");
