// SPDX-License-Identifier: GPL-2.0
/*
 * mca_event.c
 *
 *mca process event driver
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
#include <linux/ctype.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/device.h>
#include <linux/kernel.h>
#include <linux/kobject.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <mca/common/mca_sysfs.h>
#include <mca/common/mca_event.h>

static struct blocking_notifier_head mca_chains[MCA_EVENT_TYPE_END];
static DEFINE_MUTEX(mca_notify_lock);
static DEFINE_MUTEX(mca_event_dev_lock);
static struct device *mca_event_dev;

int mca_event_block_notify_register(unsigned int type,
				    struct notifier_block *nb)
{
	if (type >= MCA_EVENT_TYPE_END || !nb || !nb->notifier_call)
		return -EINVAL;
	return blocking_notifier_chain_register(&mca_chains[type], nb);
}
EXPORT_SYMBOL(mca_event_block_notify_register);

int mca_event_block_notify_unregister(unsigned int type,
				      struct notifier_block *nb)
{
	if (type >= MCA_EVENT_TYPE_END || !nb)
		return -EINVAL;
	return blocking_notifier_chain_unregister(&mca_chains[type], nb);
}
EXPORT_SYMBOL(mca_event_block_notify_unregister);

void mca_event_block_notify(unsigned int type,
			    unsigned long event, void *data)
{
	if (type >= MCA_EVENT_TYPE_END)
		return;
	mutex_lock(&mca_notify_lock);
	blocking_notifier_call_chain(&mca_chains[type], event, data);
	mutex_unlock(&mca_notify_lock);
}
EXPORT_SYMBOL(mca_event_block_notify);

/* One bounded KEY=value entry or legacy bare event token, no embedded NUL or line break. */
static int mca_event_format(const struct mca_event_notify_data *data, char *buf)
{
	int i, equals = -1;

	if (!data || !data->event || data->event_len <= 0 ||
	    data->event_len >= MCA_EVENT_NOTIFY_SIZE)
		return -EINVAL;
	for (i = 0; i < data->event_len; i++) {
		unsigned char c = data->event[i];

		if (!c || c == '\n' || c == '\r')
			return -EINVAL;
		if (equals < 0) {
			if (c == '=')
				equals = i;
			else if (!isalnum(c) && c != '_')
				return -EINVAL;
		}
	}
	if (equals == 0)
		return -EINVAL;
	memcpy(buf, data->event, data->event_len);
	buf[data->event_len] = '\0';
	return 0;
}

static int mca_event_send_env(char **envp)
{
	struct device *dev;
	int ret;

	mutex_lock(&mca_event_dev_lock);
	dev = get_device(mca_event_dev);
	mutex_unlock(&mca_event_dev_lock);
	if (!dev)
		return -ENODEV;

	ret = kobject_uevent_env(&dev->kobj, KOBJ_CHANGE, envp);
	put_device(dev);
	return ret;
}

static int mca_event_send_one(const struct mca_event_notify_data *data)
{
	char buf[MCA_EVENT_NOTIFY_SIZE];
	char *envp[] = { buf, NULL };
	int ret = mca_event_format(data, buf);

	return ret ? ret : mca_event_send_env(envp);
}

void mca_event_report_uevent(const struct mca_event_notify_data *data)
{
	int ret = mca_event_send_one(data);

	if (ret)
		pr_warn_ratelimited("MCA uevent failed: %d\n", ret);
}
EXPORT_SYMBOL(mca_event_report_uevent);

static int mca_event_send_multiple(const struct mca_event_notify_data *data,
				   unsigned int num)
{
	char (*values)[MCA_EVENT_NOTIFY_SIZE];
	char **envp;
	unsigned int i;
	int ret = -ENOMEM;

	if (!data || !num || num >= UEVENT_NUM_ENVP)
		return -EINVAL;
	values = kmalloc_array(num, sizeof(*values), GFP_KERNEL);
	if (!values)
		return -ENOMEM;
	envp = kcalloc(num + 1, sizeof(*envp), GFP_KERNEL);
	if (envp) {
		for (i = 0; i < num; i++) {
			ret = mca_event_format(&data[i], values[i]);
			if (ret)
				goto out;
			envp[i] = values[i];
		}
		ret = mca_event_send_env(envp);
	}
out:
	kfree(envp);
	kfree(values);
	return ret;
}

void mca_event_report_multiple_uevent(const struct mca_event_notify_data *data,
				      unsigned int num)
{
	int ret = mca_event_send_multiple(data, num);

	if (ret)
		pr_warn_ratelimited("MCA uevents failed: %d\n", ret);
}
EXPORT_SYMBOL(mca_event_report_multiple_uevent);

#ifdef CONFIG_SYSFS
static ssize_t trigger_store(struct device *dev, struct device_attribute *attr,
			     const char *buf, size_t count)
{
	struct mca_event_notify_data data;
	char value[MCA_EVENT_NOTIFY_SIZE];
	char *envp[] = { value, NULL };
	size_t len = count;
	int ret;

	if (!count || count >= MCA_EVENT_WR_BUF_SIZE)
		return -EINVAL;
	if (buf[len - 1] == '\n')
		len--;
	data.event = buf;
	data.event_len = (int)len;
	ret = mca_event_format(&data, value);
	if (!ret)
		ret = kobject_uevent_env(&dev->kobj, KOBJ_CHANGE, envp);
	return ret ? ret : (ssize_t)count;
}
static DEVICE_ATTR(trigger, 0220, NULL, trigger_store);
static struct attribute *mca_event_attrs[] = {
	&dev_attr_trigger.attr, NULL,
};
static const struct attribute_group mca_event_group = {
	.attrs = mca_event_attrs,
};
#endif

static int __init mca_event_init(void)
{
	int i;
#ifdef CONFIG_SYSFS
	struct device *dev;
#endif

	for (i = 0; i < MCA_EVENT_TYPE_END; i++)
		BLOCKING_INIT_NOTIFIER_HEAD(&mca_chains[i]);
#ifdef CONFIG_SYSFS
	dev = mca_sysfs_create_group("xm_power", "mca_event", &mca_event_group);
	if (IS_ERR_OR_NULL(dev))
		return dev ? PTR_ERR(dev) : -ENODEV;
	mutex_lock(&mca_event_dev_lock);
	mca_event_dev = dev;
	mutex_unlock(&mca_event_dev_lock);
#endif
	return 0;
}

static void __exit mca_event_exit(void)
{
#ifdef CONFIG_SYSFS
	struct device *dev;

	mutex_lock(&mca_event_dev_lock);
	dev = mca_event_dev;
	mca_event_dev = NULL;
	mutex_unlock(&mca_event_dev_lock);
	mca_sysfs_remove_group("xm_power", dev, &mca_event_group);
#endif
}
module_init(mca_event_init);
module_exit(mca_event_exit);

MODULE_LICENSE("GPL v2");
MODULE_DESCRIPTION("mca event driver");
MODULE_AUTHOR("liyuze1@xiaomi.com");
