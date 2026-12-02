// SPDX-License-Identifier: GPL-2.0
/*
 * mca_platform_cp_dev.c
 *
 * mca platform charge pump class driver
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
#include <mca/platform/platform_cp_class.h>
#include <mca/common/mca_log.h>
#include <mca/common/mca_parse_dts.h>
#include <mca/common/mca_sysfs.h>

#ifndef MCA_LOG_TAG
#define MCA_LOG_TAG "cp_class"
#endif
#define MCA_DIR_MAX_LENGTH 20
#define MCA_CP_MAX_NUM 3
#define STRING_MAX_LEN 200

struct cp_provider {
	struct platform_class_cp_ops *ops;
	void *data;
};

struct platform_cp_dev {
	struct device *dev;
	int cp_num;
	const char *cp_dir_list[MCA_CP_MAX_NUM];
	struct device *sysfs_dev[MCA_CP_MAX_NUM];
	int cp_dev_index[MCA_CP_MAX_NUM];
};

static DEFINE_MUTEX(cp_fsw_lock);
static bool cp_fsw_forced;

union platform_cp_propval {
	unsigned int uintval;
	int intval;
	char strval[STRING_MAX_LEN];
	bool boolval;
};

enum cp_attr_list {
	CP_PROP_CHIP_OK,
	CP_PROP_VBUS,
	CP_PROP_VUSB,
	CP_PROP_IBUS,
	CP_PROP_BATT_PRESENT,
	CP_PROP_BATT_TEMP,
	CP_PROP_VPACK,
	CP_PROP_OVPGATE,
	CP_PROP_FSW,
	CP_PROP_TDIE,
};

enum platform_cp_attr_list {
	CP_PROP_IBUS_DELTA,
	CP_RORP_IBUS_TOTAL,
	CP_PROP_WORK_MODE,
};

/* A provider may sleep or call back into the class from another operation. */
static struct cp_provider __rcu *cp_providers[CP_ROLE_MAX];
static DEFINE_MUTEX(cp_providers_lock);
DEFINE_STATIC_SRCU(cp_srcu);

static struct cp_provider *cp_provider_get(unsigned int role, int *idx)
{
	*idx = srcu_read_lock(&cp_srcu);
	if (role >= CP_ROLE_MAX)
		return NULL;
	return srcu_dereference(cp_providers[role], &cp_srcu);
}

int platform_class_cp_register_ops(unsigned int role,
		struct platform_class_cp_ops *ops, void *data)
{
	struct cp_provider *provider;

	if (role >= CP_ROLE_MAX || !ops || !data)
		return -EOPNOTSUPP;
	provider = kmalloc(sizeof(*provider), GFP_KERNEL);
	if (!provider)
		return -ENOMEM;
	provider->ops = ops;
	provider->data = data;
	mutex_lock(&cp_providers_lock);
	if (rcu_access_pointer(cp_providers[role])) {
		mutex_unlock(&cp_providers_lock);
		kfree(provider);
		return -EBUSY;
	}
	rcu_assign_pointer(cp_providers[role], provider);
	mutex_unlock(&cp_providers_lock);
	return 0;
}
EXPORT_SYMBOL(platform_class_cp_register_ops);

int platform_class_cp_unregister_ops(unsigned int role,
		struct platform_class_cp_ops *ops, void *data)
{
	struct cp_provider *provider;

	if (role >= CP_ROLE_MAX || !ops || !data)
		return -EINVAL;
	mutex_lock(&cp_providers_lock);
	provider = rcu_dereference_protected(cp_providers[role],
					     lockdep_is_held(&cp_providers_lock));
	if (!provider || provider->ops != ops || provider->data != data) {
		mutex_unlock(&cp_providers_lock);
		return -ENOENT;
	}
	RCU_INIT_POINTER(cp_providers[role], NULL);
	mutex_unlock(&cp_providers_lock);
	synchronize_srcu(&cp_srcu);
	kfree(provider);
	return 0;
}
EXPORT_SYMBOL_GPL(platform_class_cp_unregister_ops);

int platform_class_cp_set_charging_enable(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_enable)
		ret = provider->ops->cp_set_enable(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_charging_enable);

int platform_class_cp_get_charging_enabled(unsigned int role, bool *en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_enabled)
		ret = provider->ops->cp_get_enabled(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_charging_enabled);

int platform_class_cp_set_present(unsigned int role, bool present)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_present)
		ret = provider->ops->cp_set_present(present, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_present);

int platform_class_cp_set_revchg(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_revchg)
		ret = provider->ops->cp_set_revchg(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_revchg);

int platform_class_cp_set_adjustadble_timeout(unsigned int role, int timeout)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_adjustadble_timeout)
		ret = provider->ops->cp_set_adjustadble_timeout(timeout, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_adjustadble_timeout);

int platform_class_cp_get_vbus_present(unsigned int role, bool *present)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_vbus_present)
		ret = provider->ops->cp_get_vbus_present(present, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_vbus_present);

int platform_class_cp_get_present(unsigned int role, bool *present)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_present)
		ret = provider->ops->cp_get_present(present, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_present);

int platform_class_cp_get_battery_present(unsigned int role, bool *present)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_battery_present)
		ret = provider->ops->cp_get_battery_present(present, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_battery_present);

int platform_class_cp_get_battery_voltage(unsigned int role, int *vbat)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_battery_voltage)
		ret = provider->ops->cp_get_battery_voltage(vbat, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_battery_voltage);

int platform_class_cp_get_battery_current(unsigned int role, int *ibat)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_battery_current)
		ret = provider->ops->cp_get_battery_current(ibat, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_battery_current);

int platform_class_cp_get_battery_temperature(unsigned int role, int *tbat)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_battery_temperature)
		ret = provider->ops->cp_get_battery_temperature(tbat, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_battery_temperature);

int platform_class_cp_get_bus_voltage(unsigned int role, int *vbus)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_bus_voltage)
		ret = provider->ops->cp_get_bus_voltage(vbus, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_bus_voltage);

int platform_class_cp_get_bus_current(unsigned int role, int *ibus)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_bus_current)
		ret = provider->ops->cp_get_bus_current(ibus, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_bus_current);

int platform_class_cp_get_bus_temperature(unsigned int role, int *tbus)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_bus_temperature)
		ret = provider->ops->cp_get_bus_temperature(tbus, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_bus_temperature);

int platform_class_cp_get_die_temperature(unsigned int role, int *tdie)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_die_temperature)
		ret = provider->ops->cp_get_die_temperature(tdie, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_die_temperature);

int platform_class_cp_get_alarm_status(unsigned int role, int *alarm_status)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_alarm_status)
		ret = provider->ops->cp_get_alarm_status(alarm_status, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_alarm_status);

int platform_class_cp_get_fault_status(unsigned int role, int *fault_status)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_fault_status)
		ret = provider->ops->cp_get_fault_status(fault_status, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_fault_status);

int platform_class_cp_get_bus_error_status(unsigned int role, int *error_status)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_bus_error_status)
		ret = provider->ops->cp_get_bus_error_status(error_status, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_bus_error_status);

int platform_class_cp_get_reg_status(unsigned int role, int *reg_status)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_reg_status)
		ret = provider->ops->cp_get_reg_status(reg_status, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_reg_status);

int platform_class_cp_set_mode(unsigned int role, int mode)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_mode)
		ret = provider->ops->cp_set_mode(mode, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_mode);

int platform_class_cp_get_mode(unsigned int role, int *mode)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_mode)
		ret = provider->ops->cp_get_mode(mode, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_mode);

int platform_class_cp_device_init(unsigned int role, int value)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_device_init)
		ret = provider->ops->cp_device_init(value, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_device_init);

int platform_class_cp_enable_adc(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_adc)
		ret = provider->ops->cp_enable_adc(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_adc);

int platform_class_cp_get_bypass_support(unsigned int role, bool *status)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_bypass_support)
		ret = provider->ops->cp_get_bypass_support(status, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_bypass_support);

int platform_class_cp_dump_register(unsigned int role)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_dump_register)
		ret = provider->ops->cp_dump_register(provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_dump_register);

int platform_class_cp_get_chip_vendor(unsigned int role, int *chip_vendor)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_chip_vendor)
		ret = provider->ops->cp_get_chip_vendor(chip_vendor, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_chip_vendor);

int platform_class_cp_get_probe_ok(unsigned int role)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_probe_ok)
		ret = provider->ops->cp_get_probe_ok(provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_probe_ok);

int platform_class_cp_get_int_stat(unsigned int role, int channel, bool *result)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_int_stat)
		ret = provider->ops->cp_get_int_stat(channel, result, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_int_stat);

int platform_class_cp_enable_acdrv_manual(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_acdrv_manual)
		ret = provider->ops->cp_enable_acdrv_manual(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_acdrv_manual);

int platform_class_cp_enable_wpcgate(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_wpcgate)
		ret = provider->ops->cp_enable_wpcgate(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_wpcgate);

int platform_class_cp_enable_ovpgate(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_ovpgate)
		ret = provider->ops->cp_enable_ovpgate(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_ovpgate);

int platform_class_cp_enable_ovpgate_with_check(unsigned int role,
						int type_temp, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_ovpgate_with_check)
		ret = provider->ops->cp_enable_ovpgate_with_check(type_temp, en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_ovpgate_with_check);

int platform_class_cp_get_ovpgate_status(unsigned int role, bool *en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_ovpgate_status)
		ret = provider->ops->cp_get_ovpgate_status(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_ovpgate_status);

int platform_class_cp_get_usb_voltage(unsigned int role, int *vusb)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_usb_voltage)
		ret = provider->ops->cp_get_usb_voltage(vusb, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_usb_voltage);

int platform_class_cp_get_ibus_delta(int *val)
{
	int master_ibus = 0;
	int slave_ibus = 0;
	int ret = 0;

	ret = platform_class_cp_get_bus_current(CP_ROLE_MASTER, &master_ibus);
	if (ret)
		master_ibus = 0;

	ret = platform_class_cp_get_bus_current(CP_ROLE_SLAVE, &slave_ibus);
	if (ret)
		slave_ibus = 0;

	*val = abs(master_ibus - slave_ibus);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_ibus_delta);

int platform_class_cp_get_ibus_total(int *val)
{
	int master_ibus = 0;
	int slave_ibus = 0;
	int ret = 0;

	ret = platform_class_cp_get_bus_current(CP_ROLE_MASTER, &master_ibus);
	if (ret)
		master_ibus = 0;

	ret = platform_class_cp_get_bus_current(CP_ROLE_SLAVE, &slave_ibus);
	if (ret)
		slave_ibus = 0;

	*val = master_ibus + slave_ibus;
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_ibus_total);

int platform_class_cp_get_errorhl_stat(unsigned int role, int *stat)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_errorhl_stat)
		ret = provider->ops->cp_get_errorhl_stat(stat, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_errorhl_stat);

int platform_class_cp_enable_busucp(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_busucp)
		ret = provider->ops->cp_enable_busucp(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_busucp);

int platform_class_cp_get_battery_vout(unsigned int role, u32 *val)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_battery_vout)
		ret = provider->ops->cp_get_battery_vout(val, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_battery_vout);

int platform_class_cp_get_adc_enabled(unsigned int role, bool *en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_adc_enabled)
		ret = provider->ops->cp_get_adc_enabled(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_adc_enabled);

int platform_class_cp_set_busovp(unsigned int role, int val)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_busovp)
		ret = provider->ops->cp_set_busovp(val, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_busovp);

int platform_class_cp_enable_vbus_errorhi(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_vbus_errorhi)
		ret = provider->ops->cp_enable_vbus_errorhi(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_vbus_errorhi);

int platform_class_cp_enable_vbus_errorlo(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_enable_vbus_errorlo)
		ret = provider->ops->cp_enable_vbus_errorlo(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_enable_vbus_errorlo);

int platform_class_cp_set_manual_revchg_mode(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_manual_revchg_mode)
		ret = provider->ops->cp_set_manual_revchg_mode(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_manual_revchg_mode);

int platform_class_cp_set_cp_reverse_mode(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_cp_reverse_mode)
		ret = provider->ops->cp_set_cp_reverse_mode(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_cp_reverse_mode);

static int cp_apply_fsw(unsigned int role, int fsw)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_fsw)
		ret = provider->ops->cp_set_fsw(fsw, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
int platform_class_cp_set_fsw(unsigned int role, int fsw)
{
	int ret = 0;

	mutex_lock(&cp_fsw_lock);
	if (!cp_fsw_forced)
		ret = cp_apply_fsw(role, fsw);
	mutex_unlock(&cp_fsw_lock);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_fsw);

int platform_class_cp_set_default_fsw(unsigned int role)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_default_fsw)
		ret = provider->ops->cp_set_default_fsw(provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_default_fsw);

int platform_class_cp_get_fsw(unsigned int role, int *fsw)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_fsw)
		ret = provider->ops->cp_get_fsw(fsw, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_fsw);

int platform_class_cp_get_fsw_step(unsigned int role, int *fsw_step)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_fsw_step)
		ret = provider->ops->cp_get_fsw_step(fsw_step, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_fsw_step);

int platform_class_cp_get_tdie(unsigned int role, int *tdie)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_get_tdie)
		ret = provider->ops->cp_get_tdie(tdie, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_get_tdie);

int platform_class_cp_set_qb(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_qb)
		ret = provider->ops->cp_set_qb(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_qb);

int platform_class_cp_set_rcp(unsigned int role, bool en)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_rcp)
		ret = provider->ops->cp_set_rcp(en, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_rcp);

int platform_class_cp_set_pmid2outuvp_th(unsigned int role, int value)
{
	int idx, ret = -1;
	struct cp_provider *provider = cp_provider_get(role, &idx);

	if (provider && provider->ops->cp_set_pmid2outuvp_th)
		ret = provider->ops->cp_set_pmid2outuvp_th(value, provider->data);
	srcu_read_unlock(&cp_srcu, idx);
	return ret;
}
EXPORT_SYMBOL(platform_class_cp_set_pmid2outuvp_th);

static int platform_cp_dev_parse_dt(struct platform_cp_dev *cp)
{
	struct device_node *node = cp->dev->of_node;
	int count = 0;
	int ret = 0;
	int i;

	if (!node) {
		mca_log_err("device tree info missing\n");
		return -1;
	}
	ret = mca_parse_dts_u32(node, "cp-num", &cp->cp_num, 1);
	if (ret) {
		mca_log_err("get cp-num fail\n");
		return ret;
	}

	count = mca_parse_dts_count_strings(node, "cp-dir-list", MCA_CP_MAX_NUM,
					    1);
	mca_log_err("cp dir list max count: %d, %d\n", count, cp->cp_num);

	if (count < 0 || count > MCA_CP_MAX_NUM || count != cp->cp_num)
		return -EINVAL;

	for (i = 0; i < count; i++) {
		ret = mca_parse_dts_string_index(node, "cp-dir-list", i,
						 &(cp->cp_dir_list[i]));
		if (ret < 0) {
			mca_log_err("Unable to read cp-dir-list strings[%d]\n",
				    i);
			return ret;
		}
	}

	mca_log_info("%s success\n", __func__);
	return ret;
}

static ssize_t cp_sysfs_show(struct device *dev, struct device_attribute *attr,
			     char *buf);
static ssize_t cp_sysfs_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count);

struct mca_sysfs_attr_info cp_sysfs_field_tbl[] = {
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_CHIP_OK, chip_ok),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_VBUS, vbus),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_VUSB, vusb),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_IBUS, ibus),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_BATT_PRESENT, batt_present),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_BATT_TEMP, batt_temp),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_VPACK, vpack),
	mca_sysfs_attr_rw(cp_sysfs, 0664, CP_PROP_OVPGATE, ovpgate),
	mca_sysfs_attr_rw(cp_sysfs, 0664, CP_PROP_FSW, fsw),
	mca_sysfs_attr_ro(cp_sysfs, 0440, CP_PROP_TDIE, tdie),
};

#define CP_SYSFS_ATTRS_SIZE ARRAY_SIZE(cp_sysfs_field_tbl)

static struct attribute *cp_sysfs_attrs[CP_SYSFS_ATTRS_SIZE + 1];

static const struct attribute_group cp_sysfs_attr_group = {
	.attrs = cp_sysfs_attrs,
};

static ssize_t cp_sysfs_show(struct device *dev, struct device_attribute *attr,
			     char *buf)
{
	struct mca_sysfs_attr_info *attr_info;
	int *cp_index;
	union platform_cp_propval val = { 0 };
	ssize_t count = 0;
	int ret;

	attr_info = mca_sysfs_lookup_attr(attr->attr.name, cp_sysfs_field_tbl,
					  CP_SYSFS_ATTRS_SIZE);
	if (!attr_info)
		return -1;

	cp_index = (int *)dev_get_drvdata(dev);
	if (!cp_index) {
		mca_log_err("%s dev_driverdata is null\n", __func__);
		return -1;
	}
	mca_log_err("%s dev_driverdata is %d\n", __func__, *cp_index);

	switch (attr_info->sysfs_attr_name) {
	case CP_PROP_CHIP_OK:
		ret = platform_class_cp_get_present(*cp_index, &(val.boolval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.boolval);
		break;
	case CP_PROP_VBUS:
		ret = platform_class_cp_enable_adc(*cp_index, true);
		if (ret < 0)
			return ret;
		ret = platform_class_cp_get_bus_voltage(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_VUSB:
		ret = platform_class_cp_enable_adc(*cp_index, true);
		if (ret < 0)
			return ret;
		ret = platform_class_cp_get_usb_voltage(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_IBUS:
		ret = platform_class_cp_enable_adc(*cp_index, true);
		if (ret < 0)
			return ret;
		ret = platform_class_cp_get_bus_current(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_BATT_PRESENT:
		ret = platform_class_cp_get_battery_present(*cp_index, &val.boolval);
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.boolval);
		break;
	case CP_PROP_BATT_TEMP:
		ret = platform_class_cp_get_battery_temperature(*cp_index,
							  &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_VPACK:
		ret = platform_class_cp_enable_adc(*cp_index, true);
		if (ret < 0)
			return ret;
		ret = platform_class_cp_get_battery_voltage(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_OVPGATE:
		ret = platform_class_cp_get_ovpgate_status(*cp_index, &(val.boolval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.boolval);
		break;
	case CP_PROP_FSW:
		ret = platform_class_cp_get_fsw(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	case CP_PROP_TDIE:
		ret = platform_class_cp_get_tdie(*cp_index, &(val.intval));
		if (ret < 0)
			return ret;
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val.intval);
		break;
	default:
		break;
	}
	return count;
}

static ssize_t cp_sysfs_store(struct device *dev, struct device_attribute *attr,
			      const char *buf, size_t count)
{
	struct mca_sysfs_attr_info *attr_info;
	int *cp_index;
	int val = 0;
	int ret;

	attr_info = mca_sysfs_lookup_attr(attr->attr.name, cp_sysfs_field_tbl,
					  CP_SYSFS_ATTRS_SIZE);
	if (!attr_info)
		return -1;

	cp_index = (int *)dev_get_drvdata(dev);
	if (!cp_index) {
		mca_log_err("dev_driverdata is null\n");
		return -1;
	}

	mca_log_err("dev_driverdata is: %d, attr: %d, buf: %s\n", *cp_index,
		    attr_info->sysfs_attr_name, buf);
	switch (attr_info->sysfs_attr_name) {
	case CP_PROP_OVPGATE:
		if (kstrtoint(buf, 10, &val))
			return -EINVAL;
		ret = platform_class_cp_enable_ovpgate(*cp_index, val);
		if (ret < 0)
			return ret;
		break;
	case CP_PROP_FSW:
		if (kstrtoint(buf, 10, &val))
			return -EINVAL;
		if (val < 0)
			return -EINVAL;
		mutex_lock(&cp_fsw_lock);
		ret = cp_apply_fsw(*cp_index, val);
		if (!ret)
			cp_fsw_forced = val > 0;
		mutex_unlock(&cp_fsw_lock);
		if (ret < 0)
			return ret;
		break;
	default:
		break;
	}

	return count;
}

static const char *const cp_dev_list[MCA_CP_MAX_NUM] = {
	[CP_ROLE_MASTER] = "master",
	[CP_ROLE_SLAVE] = "slave",
	[CP_ROLE_THIRD] = "third",
};

static void cp_sysfs_remove_groups(struct platform_cp_dev *cp)
{
	int i;

	for (i = 0; i < cp->cp_num; i++) {
		if (!cp->sysfs_dev[i])
			continue;
		mca_sysfs_remove_group("xm_power", cp->sysfs_dev[i], &cp_sysfs_attr_group);
		cp->sysfs_dev[i] = NULL;
	}
}

static int cp_sysfs_create_group(struct platform_cp_dev *cp)
{
	unsigned long roles = 0;
	int i, role, ret;

	mca_sysfs_init_attrs(cp_sysfs_attrs, cp_sysfs_field_tbl, CP_SYSFS_ATTRS_SIZE);
	for (i = 0; i < cp->cp_num; i++) {
		const char *name = cp->cp_dir_list[i];
		int selected = -1;

		for (role = 0; role < MCA_CP_MAX_NUM; role++) {
			if (!strstr(name, cp_dev_list[role]))
				continue;
			if (selected != -1)
				goto bad_role;
			selected = role;
		}
		if (selected < 0 || (roles & BIT(selected)))
			goto bad_role;
		roles |= BIT(selected);
		cp->cp_dev_index[i] = selected;
		cp->sysfs_dev[i] = mca_sysfs_create_group("xm_power", name, &cp_sysfs_attr_group);
		if (!cp->sysfs_dev[i]) {
			ret = -ENODEV;
			goto fail;
		}
		dev_set_drvdata(cp->sysfs_dev[i], &cp->cp_dev_index[i]);
	}
	return 0;

bad_role:
	ret = -EINVAL;
fail:
	cp_sysfs_remove_groups(cp);
	return ret;
}

static ssize_t platform_cp_sysfs_show(struct device *dev,
				      struct device_attribute *attr, char *buf);
static ssize_t platform_cp_sysfs_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t count);

struct mca_sysfs_attr_info platform_cp_sysfs_field_tbl[] = {
	mca_sysfs_attr_ro(platform_cp_sysfs, 0440, CP_PROP_IBUS_DELTA,
			  ibus_delta),
	mca_sysfs_attr_ro(platform_cp_sysfs, 0440, CP_RORP_IBUS_TOTAL,
			  ibus_total),
	mca_sysfs_attr_rw(platform_cp_sysfs, 0664, CP_PROP_WORK_MODE, cp_mode),
};

#define PLATFORM_CP_SYSFS_ATTRS_SIZE ARRAY_SIZE(platform_cp_sysfs_field_tbl)

static struct attribute
	*platform_cp_sysfs_attrs[PLATFORM_CP_SYSFS_ATTRS_SIZE + 1];

static const struct attribute_group platform_cp_sysfs_attr_group = {
	.attrs = platform_cp_sysfs_attrs,
};

static ssize_t platform_cp_sysfs_show(struct device *dev,
				      struct device_attribute *attr, char *buf)
{
	struct mca_sysfs_attr_info *attr_info;
	int val = 0;
	ssize_t count = 0;

	attr_info = mca_sysfs_lookup_attr(attr->attr.name,
					  platform_cp_sysfs_field_tbl,
					  PLATFORM_CP_SYSFS_ATTRS_SIZE);
	if (!attr_info)
		return -1;

	switch (attr_info->sysfs_attr_name) {
	case CP_PROP_IBUS_DELTA:
		platform_class_cp_get_ibus_delta(&val);
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val);
		break;
	case CP_RORP_IBUS_TOTAL:
		platform_class_cp_get_ibus_total(&val);
		count = scnprintf(buf, PAGE_SIZE, "%d\n", val);
		break;
	case CP_PROP_WORK_MODE:
		break;
	default:
		break;
	}
	return count;
}

static ssize_t platform_cp_sysfs_store(struct device *dev,
				       struct device_attribute *attr,
				       const char *buf, size_t count)
{
	return 0;
}

static int platform_cp_sysfs_create_group(struct device *dev)
{
	mca_sysfs_init_attrs(platform_cp_sysfs_attrs,
			     platform_cp_sysfs_field_tbl,
			     PLATFORM_CP_SYSFS_ATTRS_SIZE);
	return mca_sysfs_create_link_group("charger", "chargerpump", dev,
					   &platform_cp_sysfs_attr_group);
}

static int platform_cp_class_probe(struct platform_device *pdev)
{
	struct platform_cp_dev *l_dev;
	int rc = 0;

	l_dev = devm_kzalloc(&pdev->dev, sizeof(*l_dev), GFP_KERNEL);
	if (!l_dev)
		return -ENOMEM;
	l_dev->dev = &pdev->dev;
	platform_set_drvdata(pdev, l_dev);
	rc = platform_cp_dev_parse_dt(l_dev);
	if (rc < 0) {
		mca_log_err("%s Couldn't parse device tree rc=%d\n", __func__,
			    rc);
		return rc;
	}

	rc = cp_sysfs_create_group(l_dev);
	if (rc)
		return rc;
	rc = platform_cp_sysfs_create_group(l_dev->dev);
	if (rc)
		cp_sysfs_remove_groups(l_dev);
	return rc;
}

static int platform_cp_class_remove(struct platform_device *pdev)
{
	struct platform_cp_dev *dev = platform_get_drvdata(pdev);

	mca_sysfs_remove_link_group("charger", "chargerpump", dev->dev,
				    &platform_cp_sysfs_attr_group);
	cp_sysfs_remove_groups(dev);
	mutex_lock(&cp_fsw_lock);
	cp_fsw_forced = false;
	mutex_unlock(&cp_fsw_lock);
	return 0;
}

static void platform_cp_class_shutdown(struct platform_device *pdev)
{
}

static const struct of_device_id match_table[] = {
	{ .compatible = "mca,platform_cp" },
	{},
};

static struct platform_driver platform_cp_class_driver = {
	.driver	= {
		.name = "platform_cp_class",
		.of_match_table = match_table,
	},
	.probe = platform_cp_class_probe,
	.shutdown = platform_cp_class_shutdown,
	.remove  = platform_cp_class_remove,

};

module_platform_driver(platform_cp_class_driver);
MODULE_DESCRIPTION("platform cp class");
MODULE_AUTHOR("liyuze1@xiaomi.com");
MODULE_LICENSE("GPL v2");
