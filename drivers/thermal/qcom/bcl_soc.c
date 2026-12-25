// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2018-2021, The Linux Foundation. All rights reserved.
 * Copyright (c) 2021-2024, Qualcomm Innovation Center, Inc. All rights reserved.
 */

#include <linux/err.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/platform_device.h>
#include <linux/power_supply.h>
#include <linux/slab.h>
#include <linux/thermal.h>
#include <linux/workqueue.h>

#include "thermal_zone_internal.h"

#define BCL_DRIVER_NAME	"bcl_soc_peripheral"

struct bcl_soc_device {
	struct notifier_block psy_nb;
	struct work_struct soc_eval_work;
	struct thermal_zone_device *tz_dev;
	int depletion;
	bool publishing;
};

/* The core stores the hysteresis. This hook enables writable sysfs attributes. */
static int bcl_soc_set_trip_hyst(struct thermal_zone_device *tz, int trip, int hysteresis)
{
	return 0;
}

static int bcl_soc_get_trend(struct thermal_zone_device *tz,
			     const struct thermal_trip *trip,
			     enum thermal_trend *trend)
{
	int temp;

	if (!tz || !trip || !trend)
		return -EINVAL;

	temp = READ_ONCE(tz->temperature);
	if (temp == THERMAL_TEMP_INVALID)
		*trend = THERMAL_TREND_STABLE;
	else if (temp >= trip->temperature)
		*trend = THERMAL_TREND_RAISING;
	else if (temp <= (s64)trip->temperature - trip->hysteresis)
		*trend = THERMAL_TREND_DROPPING;
	else
		*trend = THERMAL_TREND_STABLE;

	return 0;
}

static int bcl_read_depletion(int *val)
{
	union power_supply_propval capacity;
	struct power_supply *psy;
	int ret;

	psy = power_supply_get_by_name("battery");
	if (!psy)
		return -EAGAIN;

	ret = power_supply_get_property(psy, POWER_SUPPLY_PROP_CAPACITY, &capacity);
	power_supply_put(psy);
	if (ret)
		return ret;
	if (capacity.intval < 0 || capacity.intval > 100)
		return -ERANGE;

	*val = 100 - capacity.intval;
	return 0;
}

static int bcl_read_soc(struct thermal_zone_device *tz, int *val)
{
	struct bcl_soc_device *bcl = thermal_zone_device_priv(tz);

	/* Only the synchronous update on this worker may reuse its sample. */
	if (current_work() == &bcl->soc_eval_work && bcl->publishing) {
		*val = bcl->depletion;
		return 0;
	}

	return bcl_read_depletion(val);
}

static const struct thermal_zone_device_ops bcl_soc_ops = {
	.get_temp = bcl_read_soc,
	.set_trip_hyst = bcl_soc_set_trip_hyst,
	.get_trend = bcl_soc_get_trend,
	.change_mode = qti_tz_change_mode,
};

static void bcl_evaluate_soc(struct work_struct *work)
{
	struct bcl_soc_device *bcl = container_of(work, struct bcl_soc_device, soc_eval_work);

	/* The thermal core processes the previous trip pair on read errors. */
	if (bcl_read_depletion(&bcl->depletion))
		return;

	/*
	 * This software sensor has no programmable interrupt window. A trip
	 * equal to the current value with zero hysteresis is omitted from
	 * both set_trips bounds. Recheck on battery events in both directions,
	 * including recovery from the highest trip with no passive polling.
	 */
	bcl->publishing = true;
	thermal_zone_device_update(bcl->tz_dev, THERMAL_EVENT_TEMP_SAMPLE);
	bcl->publishing = false;
}

static int battery_supply_callback(struct notifier_block *nb,
				   unsigned long event, void *data)
{
	struct bcl_soc_device *bcl = container_of(nb, struct bcl_soc_device, psy_nb);
	struct power_supply *psy = data;

	if (event != PSY_EVENT_PROP_CHANGED || !psy || !psy->desc ||
	    !psy->desc->name || strcmp(psy->desc->name, "battery"))
		return NOTIFY_DONE;

	schedule_work(&bcl->soc_eval_work);
	return NOTIFY_OK;
}

static void bcl_soc_unregister_zone(struct device *dev, struct bcl_soc_device *bcl)
{
	/* Drop active cooling requests before the core unbinds the devices. */
	thermal_zone_device_disable(bcl->tz_dev);
	devm_thermal_of_zone_unregister(dev, bcl->tz_dev);
}

static int bcl_soc_remove(struct platform_device *pdev)
{
	struct bcl_soc_device *bcl = platform_get_drvdata(pdev);

	/* The blocking notifier is the only asynchronous work producer. */
	power_supply_unreg_notifier(&bcl->psy_nb);
	cancel_work_sync(&bcl->soc_eval_work);
	bcl_soc_unregister_zone(&pdev->dev, bcl);

	return 0;
}

static int bcl_soc_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct thermal_zone_device *tz;
	struct bcl_soc_device *bcl;
	int ret;

	bcl = devm_kzalloc(dev, sizeof(*bcl), GFP_KERNEL);
	if (!bcl)
		return -ENOMEM;

	INIT_WORK(&bcl->soc_eval_work, bcl_evaluate_soc);
	bcl->psy_nb.notifier_call = battery_supply_callback;

	tz = devm_thermal_of_zone_register(dev, 0, bcl, &bcl_soc_ops);
	if (IS_ERR(tz))
		return dev_err_probe(dev, PTR_ERR(tz), "Failed to register SOC zone\n");

	bcl->tz_dev = tz;
	ret = power_supply_reg_notifier(&bcl->psy_nb);
	if (ret) {
		bcl_soc_unregister_zone(dev, bcl);
		return dev_err_probe(dev, ret, "Failed to register battery notifier\n");
	}

	platform_set_drvdata(pdev, bcl);
	/* Catch a battery change between the initial zone read and subscription. */
	schedule_work(&bcl->soc_eval_work);
	return 0;
}

static const struct of_device_id bcl_match[] = {
	{
		.compatible = "qcom,msm-bcl-soc",
	},
	{},
};
MODULE_DEVICE_TABLE(of, bcl_match);

static struct platform_driver bcl_driver = {
	.probe  = bcl_soc_probe,
	.remove = bcl_soc_remove,
	.driver = {
		.name           = BCL_DRIVER_NAME,
		.of_match_table = bcl_match,
	},
};

module_platform_driver(bcl_driver);
MODULE_LICENSE("GPL");
