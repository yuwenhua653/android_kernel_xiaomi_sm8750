// SPDX-License-Identifier: GPL-2.0
/*
 * mca_protocol_class.c
 *
 * mca protocol class driver
 *
 * Copyright (c) 2023-2023 Xiaomi Technologies Co., Ltd.
 *
 * This software is licensed under the terms of the GNU General Public
 * License version 2, as published by the Free Software Foundation, and
 * may be copied, distributed, and modified under those terms.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See the
 * GNU General Public License for more details.
 *
 */
#include <linux/module.h>
#include <mca/common/mca_callback_registry.h>
#include <linux/stat.h>
#include <linux/init.h>
#include <linux/ctype.h>
#include <linux/err.h>
#include <linux/slab.h>
#include <linux/kernel.h>
#include <linux/device.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <mca/protocol/protocol_class.h>

DEFINE_MCA_CALLBACK_REGISTRY(adapter_callbacks, ADAPTER_PROTOCOL_MAX);

int protocol_class_register_ops(unsigned int protocol,
				struct adapter_protocol_class_ops *ops,
				void *data)
{
	return mca_callback_register(&adapter_callbacks, protocol, ops, data);
}
EXPORT_SYMBOL(protocol_class_register_ops);

int protocol_class_unregister_ops(unsigned int protocol,
				struct adapter_protocol_class_ops *ops,
				void *data)
{
	return mca_callback_unregister(&adapter_callbacks, protocol, ops, data);
}
EXPORT_SYMBOL_GPL(protocol_class_unregister_ops);

int protocol_class_set_adapter_verified(unsigned int protocol, int verified)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->set_adapter_verified)
		ret = ops->set_adapter_verified(ref.data, verified);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_set_adapter_verified);

int protocol_class_get_adapter_verified(unsigned int protocol, int *verified)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_verified)
		ret = ops->get_adapter_verified(ref.data, verified);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_verified);

int protocol_class_get_adapter_max_power(unsigned int protocol,
					 unsigned int *max_power)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_max_power)
		ret = ops->get_adapter_max_power(ref.data, max_power);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_max_power);

int protocol_class_get_adapter_pwr_max_power(unsigned int protocol,
					     unsigned int *max_power)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_pwr_max_power)
		ret = ops->get_adapter_pwr_max_power(ref.data, max_power);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_pwr_max_power);

int protocol_class_det_adapter_type(unsigned int protocol, int en)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->adapter_det_en)
		ret = ops->adapter_det_en(ref.data, en);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_det_adapter_type);

int protocol_class_get_adapter_type(unsigned int protocol, unsigned int *value)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_type)
		ret = ops->get_adapter_type(ref.data, value);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_type);

int protocol_class_get_adapter_power_cap(unsigned int protocol,
					 struct adapter_power_cap_info *cap)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_pwr_cap)
		ret = ops->get_adapter_pwr_cap(ref.data, cap);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_power_cap);

int protocol_class_set_adapter_volt_and_curr(unsigned int protocol, int volt,
					     int curr)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->set_adapter_volt_and_curr)
		ret = ops->set_adapter_volt_and_curr(ref.data, volt, curr);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_set_adapter_volt_and_curr);

int protocol_class_get_adapter_volt_and_curr(unsigned int protocol, int *volt,
					     int *curr)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_volt_and_curr)
		ret = ops->get_adapter_volt_and_curr(ref.data, volt, curr);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_volt_and_curr);

int protocol_class_get_adapter_pps_ptf(unsigned int protocol, int *pps_ptf)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_pps_ptf)
		ret = ops->get_adapter_pps_ptf(ref.data, pps_ptf);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_pps_ptf);

int protocol_class_get_adapter_info(unsigned int protocol,
				    struct adapter_vendor_info *info)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_info)
		ret = ops->get_adapter_info(ref.data, info);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_info);

int protocol_class_get_adapter_power_curve(
	unsigned int protocol, struct adapter_power_curve *pwr_curve)
{
	struct mca_callback_ref ref;
	const struct adapter_protocol_class_ops *ops =
		mca_callback_get(&adapter_callbacks, protocol, &ref);
	int ret = -1;

	if (ops && ops->get_adapter_power_curve)
		ret = ops->get_adapter_power_curve(ref.data, pwr_curve);
	mca_callback_put(&adapter_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(protocol_class_get_adapter_power_curve);

static struct platform_driver protocol_class_driver = {
	.driver	= {
		.name = "protocol_class",
	},
};

module_platform_driver(protocol_class_driver);

MODULE_DESCRIPTION("mca protocol class");
MODULE_AUTHOR("getian@xiaomi.com");
MODULE_LICENSE("GPL v2");
