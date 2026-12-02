// SPDX-License-Identifier: GPL-2.0
/*
 * mca_platform_buckchg_class.c
 *
 * mca platform buck charger class driver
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
#include <linux/platform_device.h>
#include <mca/platform/platform_buckchg_class.h>

DEFINE_MCA_CALLBACK_REGISTRY(buckchg_callbacks, MAX_BUCK_CHARGER);

int platform_class_buckchg_ops_register(unsigned int role, void *data,
					struct platform_class_buckchg_ops *ops)
{
	return mca_callback_register(&buckchg_callbacks, role, ops, data);
}
EXPORT_SYMBOL(platform_class_buckchg_ops_register);

int platform_class_buckchg_ops_unregister(unsigned int role, void *data,
					struct platform_class_buckchg_ops *ops)
{
	return mca_callback_unregister(&buckchg_callbacks, role, ops, data);
}
EXPORT_SYMBOL_GPL(platform_class_buckchg_ops_unregister);

int platform_class_buckchg_ops_enable_hvdcp(unsigned int role, int en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->enable_hvdcp)
		ret = ops->enable_hvdcp(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_enable_hvdcp);

int platform_class_buckchg_ops_get_online(unsigned int role, int *online)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_online)
		ret = ops->get_online(ref.data, online);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_online);

int platform_class_buckchg_ops_is_charge_done(unsigned int role,
					      bool *charge_done)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->is_charge_done)
		ret = ops->is_charge_done(ref.data, charge_done);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_is_charge_done);

int platform_class_buckchg_ops_get_hiz_status(unsigned int role, int *hz)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_hiz_status)
		ret = ops->get_hiz_status(ref.data, hz);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_hiz_status);

int platform_class_buckchg_ops_get_input_volt_lmt(unsigned int role, int *mV)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_input_volt_lmt)
		ret = ops->get_input_volt_lmt(ref.data, mV);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_input_volt_lmt);

int platform_class_buckchg_ops_get_input_curr_lmt(unsigned int role, int *mA)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_input_curr_lmt)
		ret = ops->get_input_curr_lmt(ref.data, mA);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_input_curr_lmt);

int platform_class_buckchg_ops_get_bus_curr(unsigned int role, int *bus_curr)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_bus_curr)
		ret = ops->get_bus_curr(ref.data, bus_curr);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_bus_curr);

int platform_class_buckchg_ops_get_bus_volt(unsigned int role, int *bus_volt)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_bus_volt)
		ret = ops->get_bus_volt(ref.data, bus_volt);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_bus_volt);

int platform_class_buckchg_ops_get_usb_sns_volt(unsigned int role,
						int *bus_volt)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_usb_sns_volt)
		ret = ops->get_usb_sns_volt(ref.data, bus_volt);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_usb_sns_volt);

int platform_class_buckchg_ops_get_ac_volt(unsigned int role, int *mV)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_ac_volt)
		ret = ops->get_ac_volt(ref.data, mV);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_ac_volt);

int platform_class_buckchg_ops_get_batt_volt_sns(unsigned int role, int *sns)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_batt_volt_sns)
		ret = ops->get_batt_volt_sns(ref.data, sns);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_batt_volt_sns);

int platform_class_buckchg_ops_get_batt_volt(unsigned int role, int *mV)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_batt_volt)
		ret = ops->get_batt_volt(ref.data, mV);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_batt_volt);

int platform_class_buckchg_ops_get_batt_curr(unsigned int role, int *mA)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_batt_curr)
		ret = ops->get_batt_curr(ref.data, mA);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_batt_curr);

int platform_class_buckchg_ops_get_sys_volt(unsigned int role, int *vsys_min)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_sys_volt)
		ret = ops->get_sys_volt(ref.data, vsys_min);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_sys_volt);

int platform_class_buckchg_ops_get_bus_tsns(unsigned int role, int *sns)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_bus_tsns)
		ret = ops->get_bus_tsns(ref.data, sns);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_bus_tsns);

int platform_class_buckchg_ops_get_batt_tsns(unsigned int role, int *sns)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_batt_tsns)
		ret = ops->get_batt_tsns(ref.data, sns);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_batt_tsns);

int platform_class_buckchg_ops_get_die_temp(unsigned int role, int *temp)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_die_temp)
		ret = ops->get_die_temp(ref.data, temp);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_die_temp);

int platform_class_buckchg_ops_get_batt_id(unsigned int role, int *id)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_batt_id)
		ret = ops->get_batt_id(ref.data, id);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_batt_id);

int platform_class_buckchg_ops_get_chg_status(unsigned int role,
					      int *chg_status)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_chg_status)
		ret = ops->get_chg_status(ref.data, chg_status);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_chg_status);

int platform_class_buckchg_ops_get_chg_type(unsigned int role, int *chg_type)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_chg_type)
		ret = ops->get_chg_type(ref.data, chg_type);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_chg_type);

int platform_class_buckchg_ops_get_term_curr(unsigned int role, int *term_curr)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_term_curr)
		ret = ops->get_term_curr(ref.data, term_curr);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_term_curr);

int platform_class_buckchg_ops_get_term_volt(unsigned int role, int *term_volt)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_term_volt)
		ret = ops->get_term_volt(ref.data, term_volt);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_term_volt);

int platform_class_buckchg_ops_get_wls_curr(unsigned int role, int *wls_curr)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_wls_curr)
		ret = ops->get_wls_curr(ref.data, wls_curr);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_wls_curr);

int platform_class_buckchg_ops_set_hiz(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_hiz)
		ret = ops->set_hiz(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_hiz);

int platform_class_buckchg_ops_set_wls_hiz(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_wls_hiz)
		ret = ops->set_wls_hiz(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_wls_hiz);

int platform_class_buckchg_ops_set_input_curr_lmt(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_input_curr_lmt)
		ret = ops->set_input_curr_lmt(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_input_curr_lmt);

int platform_class_buckchg_ops_set_wls_input_curr_lmt(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_wls_input_curr_lmt)
		ret = ops->set_wls_input_curr_lmt(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_wls_input_curr_lmt);

int platform_class_buckchg_ops_set_input_volt_lmt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_input_volt_lmt)
		ret = ops->set_input_volt_lmt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_input_volt_lmt);

int platform_class_buckchg_ops_set_ichg(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_ichg)
		ret = ops->set_ichg(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_ichg);

int platform_class_buckchg_ops_set_chg(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_chg)
		ret = ops->set_chg(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_chg);

int platform_class_buckchg_ops_set_buck_fsw(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_buck_fsw)
		ret = ops->set_buck_fsw(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_buck_fsw);

int platform_class_buckchg_ops_set_otg_curr(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_otg_curr)
		ret = ops->set_otg_curr(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_otg_curr);

int platform_class_buckchg_ops_set_otg_volt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_otg_volt)
		ret = ops->set_otg_volt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_otg_volt);

int platform_class_buckchg_ops_set_term(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_term)
		ret = ops->set_term(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_term);

int platform_class_buckchg_ops_set_term_curr(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_term_curr)
		ret = ops->set_term_curr(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_term_curr);

int platform_class_buckchg_ops_set_term_volt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_term_volt)
		ret = ops->set_term_volt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_term_volt);

int platform_class_buckchg_ops_adc_enable(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->adc_enable)
		ret = ops->adc_enable(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_adc_enable);

int platform_class_buckchg_ops_set_prechg_volt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_prechg_volt)
		ret = ops->set_prechg_volt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_prechg_volt);

int platform_class_buckchg_ops_set_prechg_curr(unsigned int role, int ma)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_prechg_curr)
		ret = ops->set_prechg_curr(ref.data, ma);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_prechg_curr);

int platform_class_buckchg_ops_force_dpdm(unsigned int role, int en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->force_dpdm)
		ret = ops->force_dpdm(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_force_dpdm);

int platform_class_buckchg_ops_request_dpdm(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->request_dpdm)
		ret = ops->request_dpdm(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_request_dpdm);

int platform_class_buckchg_ops_set_wd_timeout(unsigned int role, int ms)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_wd_timeout)
		ret = ops->set_wd_timeout(ref.data, ms);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_wd_timeout);

int platform_class_buckchg_ops_kick_wd(unsigned int role)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->kick_wd)
		ret = ops->kick_wd(ref.data);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_kick_wd);

int platform_class_buckchg_ops_set_qc_volt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_qc_volt)
		ret = ops->set_qc_volt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_qc_volt);

int platform_class_buckchg_ops_set_usb_aicl_cont_thd(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_usb_aicl_cont_thd)
		ret = ops->set_usb_aicl_cont_thd(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_usb_aicl_cont_thd);

int platform_class_buckchg_ops_get_usb_aicl_cont_thd(unsigned int role, int *mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_usb_aicl_cont_thd)
		ret = ops->get_usb_aicl_cont_thd(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_usb_aicl_cont_thd);

int platform_class_buckchg_ops_set_opt_fws(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_opt_fws)
		ret = ops->set_opt_fws(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_opt_fws);

int platform_class_buckchg_ops_usb_adapter_allow_override(unsigned int role,
							  bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->usb_adapter_allow_override)
		ret = ops->usb_adapter_allow_override(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_usb_adapter_allow_override);

int platform_class_buckchg_ops_set_qc3_volt(unsigned int role, int mv)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_qc3_volt)
		ret = ops->set_qc3_volt(ref.data, mv);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_qc3_volt);

int platform_class_buckchg_ops_get_otg_boost_src(unsigned int role,
						 int *otg_boost_src)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_otg_boost_src)
		ret = ops->get_otg_boost_src(ref.data, otg_boost_src);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_otg_boost_src);

int platform_class_buckchg_ops_get_otg_boost_enable_status(
	unsigned int role, int *otg_boost_enable_sts)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_otg_boost_enable_status)
		ret = ops->get_otg_boost_enable_status(ref.data, otg_boost_enable_sts);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_otg_boost_enable_status);

int platform_class_buckchg_ops_get_otg_gate_enable_status(
	unsigned int role, int *otg_gate_enable_sts)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_otg_gate_enable_status)
		ret = ops->get_otg_gate_enable_status(ref.data, otg_gate_enable_sts);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_otg_gate_enable_status);

int platform_class_buckchg_ops_set_otg(unsigned int role, int en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_otg)
		ret = ops->set_otg(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_otg);

int platform_class_buckchg_ops_set_boost_enable(unsigned int role,
						int src_enable)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_boost_enable)
		ret = ops->set_boost_enable(ref.data, src_enable);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_boost_enable);

int platform_class_buckchg_ops_set_boost_voltage(unsigned int role,
						 int src_value)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_boost_voltage)
		ret = ops->set_boost_voltage(ref.data, src_value);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_boost_voltage);

int platform_class_buckchg_ops_set_aicl_enable(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_aicl_enable)
		ret = ops->set_aicl_enable(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_aicl_enable);

int platform_class_buckchg_ops_set_rerun_aicl(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_rerun_aicl)
		ret = ops->set_rerun_aicl(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_rerun_aicl);

int platform_class_buckchg_ops_is_support_cid(unsigned int role, bool *en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->is_support_cid)
		ret = ops->is_support_cid(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_is_support_cid);

int platform_class_buckchg_ops_set_ship_mode(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_ship_mode)
		ret = ops->set_ship_mode(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_ship_mode);

int platform_class_buckchg_ops_get_ship_mode(unsigned int role, bool *en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_ship_mode)
		ret = ops->get_ship_mode(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_ship_mode);

int platform_class_buckchg_ops_set_wls_vdd_flag(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_wls_vdd_flag)
		ret = ops->set_wls_vdd_flag(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_wls_vdd_flag);
int platform_class_buckchg_ops_get_lpd_enable(unsigned int role, int *lpd_en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_enable)
		ret = ops->get_lpd_enable(ref.data, lpd_en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_enable);

int platform_class_buckchg_ops_get_lpd_status(unsigned int role,
					      int *lpd_status)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_status)
		ret = ops->get_lpd_status(ref.data, lpd_status);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_status);

int platform_class_buckchg_ops_get_lpd_sbu1(unsigned int role, int *lpd_sbu1)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_sbu1)
		ret = ops->get_lpd_sbu1(ref.data, lpd_sbu1);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_sbu1);

int platform_class_buckchg_ops_get_lpd_sbu2(unsigned int role, int *lpd_sbu2)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_sbu2)
		ret = ops->get_lpd_sbu2(ref.data, lpd_sbu2);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_sbu2);

int platform_class_buckchg_ops_get_lpd_cc1(unsigned int role, int *lpd_cc1)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_cc1)
		ret = ops->get_lpd_cc1(ref.data, lpd_cc1);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_cc1);

int platform_class_buckchg_ops_get_lpd_cc2(unsigned int role, int *lpd_cc2)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_cc2)
		ret = ops->get_lpd_cc2(ref.data, lpd_cc2);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_cc2);

int platform_class_buckchg_ops_get_lpd_dp(unsigned int role, int *lpd_dp)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_dp)
		ret = ops->get_lpd_dp(ref.data, lpd_dp);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_dp);

int platform_class_buckchg_ops_get_lpd_dm(unsigned int role, int *lpd_dm)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_dm)
		ret = ops->get_lpd_dm(ref.data, lpd_dm);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_dm);

int platform_class_buckchg_ops_set_lpd_sbu1(unsigned int role, int lpd_sbu1)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_lpd_sbu1)
		ret = ops->set_lpd_sbu1(ref.data, lpd_sbu1);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_lpd_sbu1);

int platform_class_buckchg_ops_set_lpd_control(unsigned int role,
					       int lpd_control)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_lpd_control)
		ret = ops->set_lpd_control(ref.data, lpd_control);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_lpd_control);

int platform_class_buckchg_ops_get_lpd_control(unsigned int role,
					       int *lpd_control)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_control)
		ret = ops->get_lpd_control(ref.data, lpd_control);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_control);

int platform_class_buckchg_ops_set_lpd_uart_control(unsigned int role,
						    int lpd_uart_control)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_lpd_uart_control)
		ret = ops->set_lpd_uart_control(ref.data, lpd_uart_control);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_lpd_uart_control);

int platform_class_buckchg_ops_get_lpd_uart_control(unsigned int role,
						    int *lpd_uart_control)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_lpd_uart_control)
		ret = ops->get_lpd_uart_control(ref.data, lpd_uart_control);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_lpd_uart_control);

int platform_class_buckchg_ops_get_pack_vbat(unsigned int role, int *pvbat)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_pack_vbat)
		ret = ops->get_pack_vbat(ref.data, pvbat);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_pack_vbat);

int platform_class_buckchg_ops_set_eu_model(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_eu_model)
		ret = ops->set_eu_model(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_eu_model);

int platform_class_buckchg_ops_is_init_ok(unsigned int role)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->is_init_ok)
		ret = ops->is_init_ok(ref.data);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_is_init_ok);

int platform_class_buckchg_ops_set_restart_aicl(unsigned int role, bool en)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_restart_aicl)
		ret = ops->set_restart_aicl(ref.data, en);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_restart_aicl);

int platform_class_buckchg_ops_get_pack_ibat(unsigned int role, int *ibat)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_pack_ibat)
		ret = ops->get_pack_ibat(ref.data, ibat);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_pack_ibat);

int platform_class_buckchg_ops_get_pack_tbat(unsigned int role, int *tbat)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_pack_tbat)
		ret = ops->get_pack_tbat(ref.data, tbat);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_pack_tbat);

int platform_class_buckchg_ops_get_aicl_status(unsigned int role, int *status)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->get_aicl_status)
		ret = ops->get_aicl_status(ref.data, status);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_get_aicl_status);

int platform_class_buckchg_ops_set_too_hot_limit(unsigned int role, int limit)
{
	struct mca_callback_ref ref;
	const struct platform_class_buckchg_ops *ops =
		mca_callback_get(&buckchg_callbacks, role, &ref);
	int ret = -1;

	if (ops && ops->set_too_hot_limit)
		ret = ops->set_too_hot_limit(ref.data, limit);
	mca_callback_put(&buckchg_callbacks, &ref);
	return ret;
}
EXPORT_SYMBOL(platform_class_buckchg_ops_set_too_hot_limit);

static struct platform_driver platform_class_buckchg_driver = {
	.driver	= {
		.name = "platform_class_buckchg",
	},
};

module_platform_driver(platform_class_buckchg_driver);
MODULE_DESCRIPTION("platform buckchg class");
MODULE_AUTHOR("liyuze1@xiaomi.com");
MODULE_LICENSE("GPL v2");
