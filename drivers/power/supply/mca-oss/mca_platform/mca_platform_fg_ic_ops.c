// SPDX-License-Identifier: GPL-2.0
/*
 * mca_platform_fg_ic_ops.c
 *
 * mca platform fuelgauge ic operation driver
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
#include <linux/kernel.h>
#include <linux/string.h>
#include <linux/mutex.h>
#include <linux/slab.h>
#include <linux/srcu.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <mca/platform/platform_fg_ic_ops.h>
#include <mca/common/mca_log.h>

/* A gauge callback can sleep and can query another gauge operation. */
struct fuelguage_info {
	void *data;
	struct fuelguage_ic_ops *ops;
};
static struct fuelguage_info __rcu *g_fg_ic_ops[FG_IC_MAX];
static DEFINE_MUTEX(fg_providers_lock);
DEFINE_STATIC_SRCU(fg_srcu);

static struct fuelguage_info *platform_get_fg_ic_ops(unsigned int role, int *idx)
{
	*idx = srcu_read_lock(&fg_srcu);
	if (role >= FG_IC_MAX)
		return NULL;
	return srcu_dereference(g_fg_ic_ops[role], &fg_srcu);
}

int platform_fg_ic_ops_register(unsigned int role, void *data,
				struct fuelguage_ic_ops *ops)
{
	struct fuelguage_info *fg;

	if (role >= FG_IC_MAX || !data || !ops)
		return -EOPNOTSUPP;
	fg = kmalloc(sizeof(*fg), GFP_KERNEL);
	if (!fg)
		return -ENOMEM;
	fg->ops = ops;
	fg->data = data;

	mutex_lock(&fg_providers_lock);
	if (rcu_access_pointer(g_fg_ic_ops[role])) {
		mutex_unlock(&fg_providers_lock);
		kfree(fg);
		return -EBUSY;
	}
	rcu_assign_pointer(g_fg_ic_ops[role], fg);
	mutex_unlock(&fg_providers_lock);
	return 0;
}
EXPORT_SYMBOL(platform_fg_ic_ops_register);

int platform_fg_ic_ops_unregister(unsigned int role, void *data,
				  struct fuelguage_ic_ops *ops)
{
	struct fuelguage_info *fg;

	if (role >= FG_IC_MAX || !data || !ops)
		return -EINVAL;
	mutex_lock(&fg_providers_lock);
	fg = rcu_dereference_protected(g_fg_ic_ops[role],
				       lockdep_is_held(&fg_providers_lock));
	if (!fg || fg->data != data || fg->ops != ops) {
		mutex_unlock(&fg_providers_lock);
		return -ENOENT;
	}
	RCU_INIT_POINTER(g_fg_ic_ops[role], NULL);
	mutex_unlock(&fg_providers_lock);
	synchronize_srcu(&fg_srcu);
	kfree(fg);
	return 0;
}
EXPORT_SYMBOL_GPL(platform_fg_ic_ops_unregister);

int platform_fg_ops_probe_ok(unsigned int ic_role, bool *ok)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_probe_ok)
		ret = fg->ops->fg_ic_probe_ok(fg->data, ok);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_probe_ok);

int platform_fg_ops_get_batt_info(unsigned int ic_role, void *info)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_batt_info)
		ret = fg->ops->fg_ic_get_batt_info(fg->data, info);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_batt_info);

int platform_fg_ops_get_soc(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_soc)
		ret = fg->ops->fg_ic_get_soc(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_soc);

int platform_fg_ops_get_rsoc(unsigned int ic_role, int *rsoc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_rsoc)
		ret = fg->ops->fg_ic_get_rsoc(fg->data, rsoc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_rsoc);

int platform_fg_ops_get_curr(unsigned int ic_role, int *curr)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_curr)
		ret = fg->ops->fg_ic_get_curr(fg->data, curr);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_curr);

int platform_fg_ops_set_verify_digest(unsigned int ic_role, char *buf)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_verify_digest)
		ret = fg->ops->fg_ic_set_verify_digest(fg->data, buf);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_verify_digest);

int platform_fg_ops_get_verify_digest(unsigned int ic_role, char *buf)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_verify_digest)
		ret = fg->ops->fg_ic_get_verify_digest(fg->data, buf);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_verify_digest);

int platform_fg_ops_set_authentic(unsigned int ic_role, int value)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_authentic)
		ret = fg->ops->fg_ic_set_authentic(fg->data, value);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_authentic);

int platform_fg_ops_get_authentic(unsigned int ic_role, int *value)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_authentic)
		ret = fg->ops->fg_ic_get_authentic(fg->data, value);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_authentic);

int platform_fg_ops_get_error_state(unsigned int ic_role, bool *error)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_error_state)
		ret = fg->ops->fg_ic_get_error_state(fg->data, error);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_error_state);

int platform_fg_ops_get_volt(unsigned int ic_role, int *volt)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_volt)
		ret = fg->ops->fg_ic_get_volt(fg->data, volt);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_volt);

int platform_fg_ops_set_temp(unsigned int ic_role, int temp)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_temp)
		ret = fg->ops->fg_ic_set_temp(fg->data, temp);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_temp);

int platform_fg_ops_get_temp(unsigned int ic_role, int *temp)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_temp)
		ret = fg->ops->fg_ic_get_temp(fg->data, temp);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_temp);

int platform_fg_ops_set_iterm(unsigned int ic_role, int curr)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_iterm)
		ret = fg->ops->fg_ic_set_iterm(fg->data, curr);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_iterm);

int platform_fg_ops_get_charge_status(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_charge_status)
		ret = fg->ops->fg_ic_get_charge_status(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_charge_status);

int platform_fg_ops_get_rm(unsigned int ic_role, int *rm)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_rm)
		ret = fg->ops->fg_ic_get_rm(fg->data, rm);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_rm);

int platform_fg_ops_get_isc_alert_level(unsigned int ic_role, int *level)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_isc_alert_level)
		ret = fg->ops->fg_ic_get_isc_alert_level(fg->data, level);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_isc_alert_level);

int platform_fg_ops_get_soa_alert_level(unsigned int ic_role, int *level)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_soa_alert_level)
		ret = fg->ops->fg_ic_get_soa_alert_level(fg->data, level);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_soa_alert_level);

int platform_fg_ops_get_fastcharge(unsigned int ic_role, int *ffc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_fastcharge)
		ret = fg->ops->fg_ic_get_fastcharge(fg->data, ffc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_fastcharge);

int platform_fg_ops_set_fastcharge(unsigned int ic_role, bool en)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_fastcharge)
		ret = fg->ops->fg_ic_set_fastcharge(fg->data, en);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_fastcharge);

int platform_fg_ops_get_chg_vol(unsigned int ic_role, int *volt)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_chg_vol)
		ret = fg->ops->fg_ic_get_chg_vol(fg->data, volt);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_chg_vol);

int platform_fg_ops_get_chip_ok(unsigned int ic_role, int *ok)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_chip_ok)
		ret = fg->ops->fg_ic_get_chip_ok(fg->data, ok);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_chip_ok);

int platform_fg_ops_get_cyclecount(unsigned int ic_role, int *cc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_cyclecount)
		ret = fg->ops->fg_ic_get_cyclecount(fg->data, cc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_cyclecount);

int platform_fg_ops_get_tte(unsigned int ic_role, int *tte)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_tte)
		ret = fg->ops->fg_ic_get_tte(fg->data, tte);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_tte);

int platform_fg_ops_get_ttf(unsigned int ic_role, int *ttf)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_ttf)
		ret = fg->ops->fg_ic_get_ttf(fg->data, ttf);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_ttf);

int platform_fg_ops_get_fcc(unsigned int ic_role, int *fcc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_fcc)
		ret = fg->ops->fg_ic_get_fcc(fg->data, fcc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_fcc);

int platform_fg_ops_get_full_design(unsigned int ic_role, int *dc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_full_design)
		ret = fg->ops->fg_ic_get_full_design(fg->data, dc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_full_design);

int platform_fg_ops_get_decimal_rate(unsigned int ic_role, int *rate)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_decimal_rate)
		ret = fg->ops->fg_ic_get_decimal_rate(fg->data, rate);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_decimal_rate);

int platform_fg_ops_get_decimal(unsigned int ic_role, int *decimal)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_decimal)
		ret = fg->ops->fg_ic_get_decimal(fg->data, decimal);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_decimal);

int platform_fg_ops_get_soh(unsigned int ic_role, int *soh)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_soh)
		ret = fg->ops->fg_ic_get_soh(fg->data, soh);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_soh);

int platform_fg_ops_get_temp_max(unsigned int ic_role, int *temp_max)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_temp_max)
		ret = fg->ops->fg_ic_get_temp_max(fg->data, temp_max);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_temp_max);

int platform_fg_ops_get_time_ot(unsigned int ic_role, int *time_ot)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_time_ot)
		ret = fg->ops->fg_ic_get_time_ot(fg->data, time_ot);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_time_ot);

int platform_fg_ops_get_batt_cell_info(unsigned int ic_role, const char **name)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_batt_cell_info)
		ret = fg->ops->fg_ic_get_batt_cell_info(fg->data, name);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_batt_cell_info);

int platform_fg_ops_get_cutoff_voltage(unsigned int ic_role, int *volt)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_cutoff_voltage)
		ret = fg->ops->fg_ic_get_cutoff_voltage(fg->data, volt);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_cutoff_voltage);

int platform_fg_ops_set_cutoff_voltage(unsigned int ic_role, int value)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_cutoff_voltage)
		ret = fg->ops->fg_ic_set_cutoff_voltage(fg->data, value);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_cutoff_voltage);

int platform_fg_ops_get_dod_count(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_dod_count)
		ret = fg->ops->fg_ic_get_dod_count(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_dod_count);

int platform_fg_ops_get_count_level1(unsigned int ic_role, int *count)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_count_level1)
		ret = fg->ops->fg_ic_get_count_level1(fg->data, count);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_count_level1);

int platform_fg_ops_get_count_level2(unsigned int ic_role, int *count)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_count_level2)
		ret = fg->ops->fg_ic_get_count_level2(fg->data, count);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_count_level2);

int platform_fg_ops_get_count_level3(unsigned int ic_role, int *count)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_count_level3)
		ret = fg->ops->fg_ic_get_count_level3(fg->data, count);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_count_level3);

int platform_fg_ops_get_count_lowtemp(unsigned int ic_role, int *count)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_count_lowtemp)
		ret = fg->ops->fg_ic_get_count_lowtemp(fg->data, count);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_count_lowtemp);

int platform_fg_ops_set_clear_count_data(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_clear_count_data)
		ret = fg->ops->fg_ic_set_clear_count_data(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_clear_count_data);

int platform_fg_ops_get_adapt_power(unsigned int ic_role, int *adapt_power)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_adapt_power)
		ret = fg->ops->fg_ic_get_adapt_power(fg->data, adapt_power);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_adapt_power);

int platform_fg_ops_get_aged_flag(unsigned int ic_role, int *flag)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_aged_flag)
		ret = fg->ops->fg_ic_get_aged_flag(fg->data, flag);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_aged_flag);

int platform_fg_ops_get_raw_soc(unsigned int ic_role, int *raw_soc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_raw_soc)
		ret = fg->ops->fg_ic_get_raw_soc(fg->data, raw_soc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_raw_soc);

int platform_fg_ops_get_real_supplement_energy(unsigned int ic_role,
					       int *supplement_energy)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_real_supplement_energy)
		ret = fg->ops->fg_ic_get_real_supplement_energy(fg->data, supplement_energy);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_real_supplement_energy);

int platform_fg_ops_get_calibration_ffc_iterm(unsigned int ic_role, int *iterm)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_calibration_ffc_iterm)
		ret = fg->ops->fg_ic_get_calibration_ffc_iterm(fg->data, iterm);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_calibration_ffc_iterm);

int platform_fg_ops_get_calibration_charge_energy(unsigned int ic_role,
						  int *charge_energy)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_calibration_charge_energy)
		ret = fg->ops->fg_ic_get_calibration_charge_energy(fg->data, charge_energy);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_calibration_charge_energy);

void platform_fg_ops_fl4p0_enable_check(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_fl4p0_enable_check)
		fg->ops->fg_ic_fl4p0_enable_check(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_fl4p0_enable_check);

void platform_fg_ops_update_fw(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_update_fw)
		fg->ops->fg_ic_update_fw(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_update_fw);

int platform_fg_ops_get_device_name(unsigned int ic_role, const char **name)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_device_name)
		ret = fg->ops->fg_ic_get_device_name(fg->data, name);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_device_name);

int platform_fg_ops_get_temp_min(unsigned int ic_role, int *temp_min)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_temp_min)
		ret = fg->ops->fg_ic_get_temp_min(fg->data, temp_min);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_temp_min);

void platform_fg_ops_set_force_report_full(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_set_force_report_full)
		fg->ops->fg_ic_set_force_report_full(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_set_force_report_full);

int platform_fg_ops_get_fc(unsigned int ic_role, bool *fc)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_fc)
		ret = fg->ops->fg_ic_get_fc(fg->data, fc);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_fc);

int platform_fg_ops_set_co(unsigned int ic_role, bool value)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_set_co)
		ret = fg->ops->fg_ic_set_co(fg->data, value);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_set_co);

void platform_fg_ops_get_ui_soh(unsigned int ic_role, int *ui_soh)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_get_ui_soh)
		fg->ops->fg_ic_get_ui_soh(fg->data, ui_soh);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_get_ui_soh);

unsigned long platform_fg_ops_get_calc_rvalue(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	unsigned long ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_calc_rvalue)
		ret = fg->ops->fg_ic_get_calc_rvalue(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_calc_rvalue);

int platform_fg_ops_get_pack_vendor(unsigned int ic_role, int *vendor)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_pack_vendor)
		ret = fg->ops->fg_ic_get_pack_vendor(fg->data, vendor);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_pack_vendor);

int platform_fg_ops_get_original_temp(unsigned int ic_role, int *temp)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_original_temp)
		ret = fg->ops->fg_ic_get_original_temp(fg->data, temp);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_original_temp);

int platform_fg_ops_get_average_current(unsigned int ic_role, int *curr)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_average_current)
		ret = fg->ops->fg_ic_get_average_current(fg->data, curr);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_average_current);

int platform_fg_ops_get_ota_update_flag(unsigned int ic_role, int *flag)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_ota_update_flag)
		ret = fg->ops->fg_ic_get_ota_update_flag(fg->data, flag);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_ota_update_flag);

int platform_fg_ops_ota_update_check(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_ota_update_check)
		ret = fg->ops->fg_ic_ota_update_check(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_ota_update_check);

void platform_fg_ops_get_batt_abnormal_info(unsigned int ic_role, int *info)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_get_batt_abnormal_info)
		fg->ops->fg_ic_get_batt_abnormal_info(fg->data, info);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_get_batt_abnormal_info);

int platform_fg_ops_get_first_usage_date(unsigned int ic_role, u8 *buf)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_first_usage_date)
		ret = fg->ops->fg_ic_get_first_usage_date(fg->data, buf);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_first_usage_date);

int platform_fg_ops_get_manufacturing_date(unsigned int ic_role, u8 *buf)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);
	int ret = -EOPNOTSUPP;

	if (fg && fg->ops->fg_ic_get_manufacturing_date)
		ret = fg->ops->fg_ic_get_manufacturing_date(fg->data, buf);
	srcu_read_unlock(&fg_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_fg_ops_get_manufacturing_date);

void platform_fg_ops_set_first_usage_date(unsigned int ic_role,
					  const char *date)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_set_first_usage_date)
		fg->ops->fg_ic_set_first_usage_date(fg->data, date);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_set_first_usage_date);

void platform_fg_ops_qbg_send_chg_data(unsigned int ic_role)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(ic_role, &idx);

	if (fg && fg->ops->fg_ic_qbg_send_chg_data)
		fg->ops->fg_ic_qbg_send_chg_data(fg->data);
	srcu_read_unlock(&fg_srcu, idx);
}
EXPORT_SYMBOL(platform_fg_ops_qbg_send_chg_data);

/* Take the snapshot before removal can release the provider or its module. */
static const char *fg_copy_name(unsigned int role, char *dst, size_t size, bool cell)
{
	int idx;
	struct fuelguage_info *fg = platform_get_fg_ic_ops(role, &idx);
	const char *name = NULL;
	const char *result = NULL;
	int (*get_name)(void *, const char **);

	if (fg && dst && size) {
		get_name = cell ? fg->ops->fg_ic_get_batt_cell_info :
				  fg->ops->fg_ic_get_device_name;
		if (get_name && !get_name(fg->data, &name) && name &&
		    strscpy(dst, name, size) >= 0)
			result = dst;
	}
	srcu_read_unlock(&fg_srcu, idx);
	return result;
}

const char *platform_fg_ops_copy_device_name(unsigned int role, char *dst, size_t size)
{
	return fg_copy_name(role, dst, size, false);
}
EXPORT_SYMBOL_GPL(platform_fg_ops_copy_device_name);

const char *platform_fg_ops_copy_cell_name(unsigned int role, char *dst, size_t size)
{
	return fg_copy_name(role, dst, size, true);
}
EXPORT_SYMBOL_GPL(platform_fg_ops_copy_cell_name);

static struct platform_driver platform_fg_ops_driver = {
	.driver	= {
		.name = "platform_fg_ops",
	},
};

module_platform_driver(platform_fg_ops_driver);
MODULE_DESCRIPTION("platform fg ops");
MODULE_AUTHOR("liyuze1@xiaomi.com");
MODULE_LICENSE("GPL v2");
