// SPDX-License-Identifier: GPL-2.0-only
/*
 * Annibale thermal HAL. The OS4 and AOSP interfaces share the original
 * MiCode thermal_message ABI, adding camera/thermal and power_save attributes.
 * Temperatures and limits are supplied by the board's HAL and CPU OPP tables.
 */
#include <linux/cpufreq.h>
#include <linux/kernel.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/pm_qos.h>
#include <linux/power_supply.h>
#include <linux/soc/qcom/panel_event_notifier.h>
#include <linux/workqueue.h>
#include <mca/common/mca_event.h>
#include <mca/smartchg/smart_chg_class.h>
#include "thermal_core.h"
#include "mi_thermal_hal.h"

static struct device *message_dev;
static struct device *powersave_dev;
static struct device_node *sensor_node;
static const char *board_sensor = "invalid";
static void *panel_cookie;
static int screen_state, usb_online;
static DEFINE_MUTEX(text_lock);

struct thermal_int_attr {
	struct device_attribute attr;
	atomic_t value;
};

static ssize_t int_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct thermal_int_attr *entry = container_of(attr, struct thermal_int_attr, attr);

	return sysfs_emit(buf, "%d\n", atomic_read(&entry->value));
}

static ssize_t int_store(struct device *dev, struct device_attribute *attr,
			 const char *buf, size_t count)
{
	struct thermal_int_attr *entry = container_of(attr, struct thermal_int_attr, attr);
	int value, ret;

	ret = kstrtoint(buf, 10, &value);
	if (ret)
		return ret;
	atomic_set(&entry->value, value);
	return count;
}

#define MI_INT(name, init) \
	static struct thermal_int_attr dev_attr_##name = { \
		.attr = __ATTR(name, 0664, int_show, int_store), .value = ATOMIC_INIT(init) \
	}
MI_INT(temp_state, 0);
MI_INT(balance_mode, 0);
MI_INT(modem_limit, 0);
MI_INT(wifi_limit, 0);
MI_INT(flash_state, 0);
MI_INT(torch_level, 0);
MI_INT(torch_real_level, -1);
MI_INT(thermal_max_brightness, 0);
MI_INT(display_therm_temp, 0);
MI_INT(voice_limit, 0);
MI_INT(super_hdr, 0);
MI_INT(cloud_game, 0);
MI_INT(dynamic_tj, 0);
MI_INT(market_download_limit, 0);
MI_INT(board_sensor_temp_comp, 0);
MI_INT(poor_modem_limit, 0);
MI_INT(cpu_nolimit_temp, 0);
MI_INT(ntn_limit, 0);
MI_INT(modem_level, 0);
MI_INT(boot_complete, 0);
MI_INT(charger_temp, -1);
MI_INT(powersave_mode, -1);
MI_INT(power_level, -1);

struct thermal_text_attr {
	struct device_attribute attr;
	char value[128];
};

static ssize_t text_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	struct thermal_text_attr *entry = container_of(attr, struct thermal_text_attr, attr);
	ssize_t ret;

	mutex_lock(&text_lock);
	ret = sysfs_emit(buf, "%s", entry->value);
	mutex_unlock(&text_lock);
	return ret;
}

static ssize_t text_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	struct thermal_text_attr *entry = container_of(attr, struct thermal_text_attr, attr);
	int ret;

	mutex_lock(&text_lock);
	ret = mi_thermal_store_text(entry->value, sizeof(entry->value), buf, count);
	mutex_unlock(&text_lock);
	return ret ? ret : count;
}

#define MI_TEXT(name, mode, store_fn) \
	static struct thermal_text_attr dev_attr_##name = { \
		.attr = __ATTR(name, mode, text_show, store_fn) \
	}
MI_TEXT(boost, 0644, text_store);
MI_TEXT(board_sensor_second_temp, 0664, text_store);
MI_TEXT(board_sensor_other_temp, 0664, text_store);
MI_TEXT(ambient_sensor_temp, 0664, text_store);

static ssize_t board_temp_store(struct device *dev, struct device_attribute *attr,
				const char *buf, size_t count)
{
	int value, ret;

	ret = kstrtoint(buf, 10, &value);
	if (ret)
		return ret;
	ret = text_store(dev, attr, buf, count);
	if (ret < 0)
		return ret;
	mca_event_block_notify(MCA_EVENT_TYPE_THERMAL_TEMP,
			       MCA_EVENT_THERMAL_BOARD_TEMP_CHANGE, &value);
	return count;
}
MI_TEXT(board_sensor_temp, 0664, board_temp_store);

static atomic_t scene = ATOMIC_INIT(-1);

static ssize_t sconfig_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", atomic_read(&scene));
}

static ssize_t sconfig_store(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	int value, ret;

	ret = kstrtoint(buf, 10, &value);
	if (ret)
		return ret;
	atomic_set(&scene, value);
	mca_smartchg_set_scene(value);
	return count;
}
static DEVICE_ATTR(sconfig, 0664, sconfig_show, sconfig_store);

static ssize_t board_sensor_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%s", board_sensor);
}
static DEVICE_ATTR(board_sensor, 0664, board_sensor_show, NULL);

static ssize_t ambient_sensor_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "ABT-SENSOR");
}
static DEVICE_ATTR(ambient_sensor, 0664, ambient_sensor_show, NULL);

static ssize_t screen_state_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(screen_state));
}
static DEVICE_ATTR(screen_state, 0664, screen_state_show, NULL);

static ssize_t usb_online_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(usb_online));
}
static DEVICE_ATTR(usb_online, 0664, usb_online_show, NULL);

struct thermal_cpu_request {
	struct list_head node;
	struct cpufreq_policy *policy;
	struct freq_qos_request qos;
};
static LIST_HEAD(cpu_requests);
static DEFINE_MUTEX(cpu_lock);

static int apply_cpu_limit(unsigned int cpu, unsigned int limit)
{
	struct cpufreq_frequency_table *entry;
	struct cpufreq_policy *policy;
	struct thermal_cpu_request *request;
	unsigned int freq = 0;
	int ret = 0;

	if (cpu >= nr_cpu_ids || !cpu_possible(cpu))
		return -EINVAL;
	policy = cpufreq_cpu_get(cpu);
	if (!policy)
		return -ENODEV;
	/* The stock ABI names a cluster by its policy CPU. */
	if (cpu != policy->cpu) {
		cpufreq_cpu_put(policy);
		return 0;
	}
	mutex_lock(&cpu_lock);
	if (!policy->freq_table) {
		ret = -ENODEV;
		goto out;
	}
	cpufreq_for_each_valid_entry(entry, policy->freq_table)
		freq = mi_thermal_floor(freq, entry->frequency, limit);
	/* Stock leaves its current request intact when below the lowest OPP. */
	if (!freq)
		goto out;
	list_for_each_entry(request, &cpu_requests, node) {
		if (request->policy == policy) {
			ret = freq_qos_update_request(&request->qos, freq);
			goto out;
		}
	}
	request = kzalloc(sizeof(*request), GFP_KERNEL);
	if (!request) {
		ret = -ENOMEM;
		goto out;
	}
	ret = freq_qos_add_request(&policy->constraints, &request->qos, FREQ_QOS_MAX, freq);
	if (ret < 0) {
		kfree(request);
		goto out;
	}
	request->policy = policy;
	list_add(&request->node, &cpu_requests);
	mutex_unlock(&cpu_lock);
	return 0;
out:
	mutex_unlock(&cpu_lock);
	cpufreq_cpu_put(policy);
	return ret < 0 ? ret : 0;
}

static ssize_t cpu_limits_show(struct device *dev, struct device_attribute *attr, char *buf)
{
	return 0;
}

static ssize_t cpu_limits_store(struct device *dev, struct device_attribute *attr,
				const char *buf, size_t count)
{
	unsigned int cpu, limit;
	char trailing;
	int ret;

	if (sscanf(buf, "cpu%u %u %c", &cpu, &limit, &trailing) != 2)
		return -EINVAL;
	ret = apply_cpu_limit(cpu, limit);
	return ret < 0 ? ret : count;
}
static DEVICE_ATTR(cpu_limits, 0664, cpu_limits_show, cpu_limits_store);

#define MI_VALUE(name) (&dev_attr_##name.attr.attr)
#define MI_DEVICE(name) (&dev_attr_##name.attr)
static struct attribute *message_attrs[] = {
	MI_VALUE(temp_state), MI_DEVICE(cpu_limits), MI_DEVICE(sconfig),
	MI_DEVICE(screen_state), MI_VALUE(boost), MI_DEVICE(board_sensor),
	MI_VALUE(board_sensor_temp), MI_VALUE(board_sensor_second_temp),
	MI_VALUE(board_sensor_other_temp), MI_VALUE(balance_mode), MI_VALUE(modem_limit),
	MI_VALUE(wifi_limit), MI_VALUE(flash_state), MI_VALUE(torch_level),
	MI_VALUE(torch_real_level), MI_VALUE(thermal_max_brightness),
	MI_VALUE(display_therm_temp), MI_VALUE(voice_limit), MI_VALUE(super_hdr),
	MI_VALUE(cloud_game), MI_VALUE(dynamic_tj), MI_VALUE(market_download_limit),
	MI_VALUE(board_sensor_temp_comp), MI_VALUE(poor_modem_limit),
	MI_VALUE(cpu_nolimit_temp), MI_VALUE(ntn_limit), MI_VALUE(modem_level),
	MI_DEVICE(ambient_sensor), MI_VALUE(ambient_sensor_temp), MI_VALUE(boot_complete),
	MI_VALUE(charger_temp), MI_DEVICE(usb_online), NULL
};
ATTRIBUTE_GROUPS(message);
static struct attribute *powersave_attrs[] = {
	MI_VALUE(powersave_mode), MI_VALUE(power_level), NULL
};
ATTRIBUTE_GROUPS(powersave);

static void usb_update(struct work_struct *work)
{
	struct power_supply *psy = power_supply_get_by_name("usb");
	union power_supply_propval value;

	if (!psy)
		return;
	if (!power_supply_get_property(psy, POWER_SUPPLY_PROP_ONLINE, &value)) {
		WRITE_ONCE(usb_online, value.intval);
		sysfs_notify(&message_dev->kobj, NULL, "usb_online");
	}
	power_supply_put(psy);
}
static DECLARE_WORK(usb_work, usb_update);

static int usb_notice(struct notifier_block *nb, unsigned long event, void *data)
{
	struct power_supply *psy = data;

	if (psy && !strcmp(psy->desc->name, "usb"))
		schedule_work(&usb_work);
	return NOTIFY_OK;
}
static struct notifier_block usb_notifier = { .notifier_call = usb_notice };

static void panel_notice(enum panel_event_notifier_tag tag,
			 struct panel_event_notification *notification, void *data)
{
	int lit;

	if (!notification || notification->notif_data.early_trigger ||
	    tag != PANEL_EVENT_NOTIFICATION_PRIMARY)
		return;
	switch (notification->notif_type) {
	case DRM_PANEL_EVENT_UNBLANK:
		lit = 1;
		break;
	case DRM_PANEL_EVENT_BLANK:
	case DRM_PANEL_EVENT_BLANK_LP:
		lit = 0;
		break;
	default:
		return;
	}
	if (xchg(&screen_state, lit) != lit)
		sysfs_notify(&message_dev->kobj, NULL, "screen_state");
}

static void find_panel(struct work_struct *work);
static DECLARE_DELAYED_WORK(panel_work, find_panel);

static void find_panel(struct work_struct *work)
{
	struct device_node *screen, *node;
	struct drm_panel *panel;
	int i, count;

	screen = of_find_node_by_name(NULL, "thermal-screen");
	if (!screen)
		return;
	count = of_count_phandle_with_args(screen, "panel", NULL);
	for (i = 0; i < count; i++) {
		node = of_parse_phandle(screen, "panel", i);
		if (!node)
			continue;
		panel = of_drm_find_panel(node);
		of_node_put(node);
		if (IS_ERR_OR_NULL(panel))
			continue;
		panel_cookie = panel_event_notifier_register(PANEL_EVENT_NOTIFICATION_PRIMARY,
				PANEL_EVENT_NOTIFIER_ANNIBALE_THERMAL, panel, panel_notice, NULL);
		if (IS_ERR(panel_cookie)) {
			pr_err_ratelimited("mi_thermal: panel notifier failed: %ld\n",
					   PTR_ERR(panel_cookie));
			panel_cookie = NULL;
		}
		break;
	}
	of_node_put(screen);
	if (!panel_cookie && count > 0)
		schedule_delayed_work(&panel_work, 5 * HZ);
}

static void release_cpu_requests(void)
{
	struct thermal_cpu_request *request, *next;

	list_for_each_entry_safe(request, next, &cpu_requests, node) {
		freq_qos_remove_request(&request->qos);
		cpufreq_cpu_put(request->policy);
		list_del(&request->node);
		kfree(request);
	}
}

static int __init mi_thermal_init(void)
{
	int ret;

	sensor_node = of_find_node_by_name(NULL, "thermal-message");
	if (sensor_node)
		of_property_read_string(sensor_node, "board-sensor", &board_sensor);
	message_dev = thermal_create_abi_device("thermal_message", message_groups);
	if (IS_ERR(message_dev)) {
		ret = PTR_ERR(message_dev);
		goto release_node;
	}
	powersave_dev = thermal_create_abi_device("power_save", powersave_groups);
	if (IS_ERR(powersave_dev)) {
		ret = PTR_ERR(powersave_dev);
		goto unregister_message;
	}
	ret = power_supply_reg_notifier(&usb_notifier);
	if (ret)
		goto unregister_power;
	schedule_work(&usb_work);
	schedule_delayed_work(&panel_work, 5 * HZ);
	return 0;

unregister_power:
	device_unregister(powersave_dev);
unregister_message:
	device_unregister(message_dev);
	release_cpu_requests();
release_node:
	of_node_put(sensor_node);
	return ret;
}

static void __exit mi_thermal_exit(void)
{
	cancel_delayed_work_sync(&panel_work);
	if (panel_cookie)
		panel_event_notifier_unregister_sync(panel_cookie);
	power_supply_unreg_notifier(&usb_notifier);
	cancel_work_sync(&usb_work);
	device_unregister(powersave_dev);
	device_unregister(message_dev);
	release_cpu_requests();
	of_node_put(sensor_node);
}
module_init(mi_thermal_init);
module_exit(mi_thermal_exit);

MODULE_DESCRIPTION("Xiaomi Annibale thermal HAL interface");
MODULE_AUTHOR("Xiaomi thermal team and Annibale OSS contributors");
MODULE_LICENSE("GPL v2");
