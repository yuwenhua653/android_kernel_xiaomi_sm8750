// SPDX-License-Identifier: GPL-2.0-only
/* Copyright (c) Qualcomm Technologies, Inc. and/or its subsidiaries. */

#include <linux/platform_device.h>
#include <linux/ipc_logging.h>
#include <linux/refcount.h>
#include <linux/device.h>
#include <linux/module.h>
#include <linux/mm.h>
#include <linux/highmem.h>
#include <linux/xarray.h>
#include <linux/skbuff.h>
#include <linux/rpmsg.h>
#include <linux/cdev.h>
#include <linux/slab.h>
#include <linux/poll.h>
#include <linux/idr.h>
#include <linux/hashtable.h>
#include <linux/of.h>
#include <linux/fs.h>
#include <linux/uaccess.h>
#include <linux/termios.h>
#include <linux/string.h>

#include "qcom_glink_native.h"

/* Define IPC Logging Macros */
#define GLINK_PKT_IPC_LOG_PAGE_CNT 32
static void *glink_pkt_ilctxt;

#define GLINK_PKT_INFO(x, ...)						     \
	ipc_log_string(glink_pkt_ilctxt, "[%s]: "x, __func__, ##__VA_ARGS__)

#define GLINK_PKT_ERR(x, ...)						     \
do {									     \
	printk_ratelimited("%s[%s]: " x, KERN_ERR, __func__, ##__VA_ARGS__); \
	ipc_log_string(glink_pkt_ilctxt, "%s[%s]: " x, "", __func__,         \
			##__VA_ARGS__);\
} while (0)

#define GLINK_PKT_IOCTL_MAGIC (0xC3)

#define GLINK_PKT_IOCTL_QUEUE_RX_INTENT \
	_IOW(GLINK_PKT_IOCTL_MAGIC, 0, unsigned int)

struct glink_pkt_zerocopy_receive {
	__u64 address;      /* in: address of mapping */
	__u32 length;       /* out: number of bytes to map/mapped */
	__u32 offset;   /* out: amount of bytes to skip */
};

#define GLINK_PKT_IOCTL_ZC_RECV \
	_IOWR(GLINK_PKT_IOCTL_MAGIC, 1, struct glink_pkt_zerocopy_receive)

#define GLINK_PKT_IOCTL_ZC_DONE \
	_IOWR(GLINK_PKT_IOCTL_MAGIC, 2, struct glink_pkt_zerocopy_receive)

#define MODULE_NAME "glink_pkt"
static dev_t glink_pkt_major;
static struct class *glink_pkt_class;
static int num_glink_pkt_devs;

static DEFINE_IDA(glink_pkt_minor_ida);
static DEFINE_MUTEX(glink_pkt_probe_lock);
static LIST_HEAD(glink_pkt_ports);
static DEFINE_HASHTABLE(glink_pkt_endpoints, 5);
static DEFINE_SPINLOCK(glink_pkt_endpoint_lock);

/**
 * struct glink_pkt_device - driver context, relates rpdev to cdev
 * @endpoint: published RPMSG endpoint for RX and signal callbacks
 * @node: holds channel strings through the last open file
 * @port: fully registered port in the platform driver's list
 * @online: allow new opens while published
 * @generation: invalidate pending receive slots after remote restart
 * @dev:	glink pkt device
 * @cdev:	cdev for the glink pkt device
 * @lock:	synchronization of @rpdev and @open_tout modifications
 * @ch_open:	wait object for opening the glink channel
 * @refcount:	count how many userspace clients have handles
 * @rpdev:	underlaying rpmsg device
 * @rx_done:	cache whether rpdev can support external rx done
 * @queue_lock:	synchronization of @queue operations
 * @queue:	incoming message queue
 * @readq:	wait object for incoming queue
 * @sig_change:	flag to indicate serial signal change
 * @fragmented_read: set from dt node for partial read
 * @enable_ch_close: set from dt node for unregister driver on close syscall
 * @drv_lock:	lock to protect rpmsg driver variable
 * @drv:	rpmsg driver for registering to rpmsg bus
 * @drv_registered: status of rpmsg driver
 * @dev_name:	/dev/@dev_name for glink_pkt device
 * @ch_name:	glink channel to match to
 * @edge:	glink edge to match to
 * @open_tout:	timeout for open syscall, configurable in sysfs
 * @rskb_read_lock: Lock to protect rskb during read syscalls
 * @rskb:       current skb being read
 * @rdata:      data pointer in current skb
 * @rdata_len:  remaining data to be read from skb
 */
struct glink_pkt_device {
	struct list_head port;
	struct hlist_node endpoint;
	struct device_node *node;
	bool online;
	struct device dev;
	struct cdev cdev;

	struct mutex lock;
	struct completion ch_open;
	refcount_t refcount;
	struct rpmsg_device *rpdev;
	bool rx_done;

	spinlock_t queue_lock;
	struct sk_buff_head queue;
	u64 generation;
	wait_queue_head_t readq;
	int sig_change;
	bool fragmented_read;
	bool enable_ch_close;

	struct mutex drv_lock;
	struct rpmsg_driver drv;
	bool drv_registered;

	const char *dev_name;
	const char *ch_name;
	const char *edge;
	int open_tout;

	struct mutex rskb_read_lock;
	struct sk_buff *rskb;
	unsigned char *rdata;
	size_t rdata_len;
};

#define dev_to_gpdev(_dev) container_of(_dev, struct glink_pkt_device, dev)
#define cdev_to_gpdev(_cdev) container_of(_cdev, struct glink_pkt_device, cdev)
#define drv_to_rpdrv(_drv) container_of(_drv, struct rpmsg_driver, drv)
#define rpdrv_to_gpdev(_rdrv) container_of(_rdrv, struct glink_pkt_device, drv)

static ssize_t open_timeout_store(struct device *dev,
				  struct device_attribute *attr,
				  const char *buf, size_t n)
{
	struct glink_pkt_device *gpdev = dev_to_gpdev(dev);
	long tmp;

	mutex_lock(&gpdev->lock);
	if (kstrtol(buf, 0, &tmp)) {
		mutex_unlock(&gpdev->lock);
		GLINK_PKT_ERR("unable to convert string to int for /dev/%s\n",
			      gpdev->dev_name);
		return -EINVAL;
	}
	if (tmp < 0 || tmp > INT_MAX / 1000) {
		mutex_unlock(&gpdev->lock);
		return -ERANGE;
	}
	WRITE_ONCE(gpdev->open_tout, tmp);
	mutex_unlock(&gpdev->lock);

	return n;
}

static ssize_t open_timeout_show(struct device *dev,
				 struct device_attribute *attr,
				 char *buf)
{
	struct glink_pkt_device *gpdev = dev_to_gpdev(dev);
	ssize_t ret;

	mutex_lock(&gpdev->lock);
	ret = scnprintf(buf, PAGE_SIZE, "%d\n", gpdev->open_tout);
	mutex_unlock(&gpdev->lock);

	return ret;
}

static DEVICE_ATTR_RW(open_timeout);

/* Keep the skb allocation owned by the networking core. The deferred
 * GLINK buffer is a separate transport object, never an skb head.
 */
struct glink_pkt_rx {
	void *data;
	unsigned int len;
};

#define GLINK_PKT_RX(skb) ((struct glink_pkt_rx *)((skb)->cb))

static void glink_pkt_kfree_skb(struct glink_pkt_device *gpdev, struct sk_buff *skb)
{
	int ret;

	if (gpdev->rx_done) {
		ret = qcom_glink_rx_done(gpdev->rpdev->ept, GLINK_PKT_RX(skb)->data);
		if (ret < 0)
			GLINK_PKT_INFO("Failed channel:%s ret:%d\n", gpdev->ch_name, ret);
	}
	kfree_skb(skb);
}

static void glink_pkt_clear_queues(struct glink_pkt_device *gpdev)
{
	struct sk_buff_head queue;
	struct sk_buff *skb;
	unsigned long flags;

	lockdep_assert_held(&gpdev->lock);
	__skb_queue_head_init(&queue);
	spin_lock_irqsave(&gpdev->queue_lock, flags);
	if (gpdev->rskb) {
		__skb_queue_tail(&queue, gpdev->rskb);
		gpdev->rskb = NULL;
		gpdev->rdata = NULL;
		gpdev->rdata_len = 0;
	}
	skb_queue_splice_tail_init(&gpdev->queue, &queue);
	spin_unlock_irqrestore(&gpdev->queue_lock, flags);

	while ((skb = __skb_dequeue(&queue)))
		glink_pkt_kfree_skb(gpdev, skb);
}

static int glink_pkt_rpdev_no_copy_cb(struct glink_pkt_device *gpdev, void *buf, int len)
{
	unsigned long flags;
	struct sk_buff *skb;

	GLINK_PKT_INFO("Data received on:%s len:%d\n", gpdev->ch_name, len);

	skb = alloc_skb(0, GFP_ATOMIC);
	if (!skb) {
		GLINK_PKT_ERR("Failed to allocate skb\n");
		return -ENOMEM;
	}

	BUILD_BUG_ON(sizeof(struct glink_pkt_rx) > sizeof(skb->cb));
	GLINK_PKT_RX(skb)->data = buf;
	GLINK_PKT_RX(skb)->len = len;

	spin_lock_irqsave(&gpdev->queue_lock, flags);
	skb_queue_tail(&gpdev->queue, skb);
	spin_unlock_irqrestore(&gpdev->queue_lock, flags);

	/* wake up any blocking processes, waiting for new data */
	wake_up_interruptible(&gpdev->readq);

	GLINK_PKT_INFO("Data queued on:%s len:%d\n", gpdev->ch_name, len);

	return RPMSG_DEFER;
}

static int glink_pkt_rpdev_copy_cb(struct glink_pkt_device *gpdev, void *buf, int len)
{
	unsigned long flags;
	struct sk_buff *skb;

	GLINK_PKT_INFO("Data received on:%s len:%d\n", gpdev->ch_name, len);
	skb = alloc_skb(len, GFP_ATOMIC);
	if (!skb) {
		GLINK_PKT_ERR("Failed to allocate skb\n");
		return -ENOMEM;
	}

	skb_put_data(skb, buf, len);
	GLINK_PKT_RX(skb)->data = skb->data;
	GLINK_PKT_RX(skb)->len = len;

	spin_lock_irqsave(&gpdev->queue_lock, flags);
	skb_queue_tail(&gpdev->queue, skb);
	spin_unlock_irqrestore(&gpdev->queue_lock, flags);

	/* wake up any blocking processes, waiting for new data */
	wake_up_interruptible(&gpdev->readq);

	GLINK_PKT_INFO("Data queued on:%s len:%d\n", gpdev->ch_name, len);

	return 0;
}

/* During teardown, compare opaque keys only. In particular,
 * never dereference a retired endpoint or another driver's private data.
 */
static struct glink_pkt_device *glink_pkt_lookup(struct rpmsg_device *rpdev)
{
	struct glink_pkt_device *gpdev;

	hash_for_each_possible_rcu(glink_pkt_endpoints, gpdev, endpoint,
				   (unsigned long)rpdev)
		if (gpdev->rpdev == rpdev)
			return gpdev;
	return NULL;
}

static int glink_pkt_rpdev_cb(struct rpmsg_device *rpdev, void *buf, int len,
			      void *priv, u32 addr)
{
	struct glink_pkt_device *gpdev;
	int ret = -ENETRESET;

	if (!buf || len <= 0)
		return -EINVAL;

	rcu_read_lock();
	gpdev = glink_pkt_lookup(rpdev);
	if (gpdev) {
		if (gpdev->rx_done)
			ret = glink_pkt_rpdev_no_copy_cb(gpdev, buf, len);
		else
			ret = glink_pkt_rpdev_copy_cb(gpdev, buf, len);
	}
	rcu_read_unlock();
	return ret;
}

static int glink_pkt_rpdev_sigs(struct rpmsg_device *rpdev, void *priv,
				u32 old, u32 new)
{
	struct glink_pkt_device *gpdev;
	unsigned long flags;

	rcu_read_lock();
	gpdev = glink_pkt_lookup(rpdev);
	if (gpdev) {
		spin_lock_irqsave(&gpdev->queue_lock, flags);
		gpdev->sig_change = true;
		spin_unlock_irqrestore(&gpdev->queue_lock, flags);
		wake_up_interruptible(&gpdev->readq);
	}
	rcu_read_unlock();
	return 0;
}

static int glink_pkt_rpdev_probe(struct rpmsg_device *rpdev)
{
	struct device_driver *drv = rpdev->dev.driver;
	struct rpmsg_driver *rpdrv = drv_to_rpdrv(drv);
	struct glink_pkt_device *gpdev = rpdrv_to_gpdev(rpdrv);

	mutex_lock(&gpdev->lock);
	if (gpdev->rpdev) {
		mutex_unlock(&gpdev->lock);
		return -EBUSY;
	}
	gpdev->rpdev = rpdev;

	if (!strcmp(gpdev->edge, "slate")) {
		gpdev->rx_done = false;
	} else {
		int ret = qcom_glink_register_signals_cb(rpdev->ept, glink_pkt_rpdev_sigs);

		if (ret) {
			gpdev->rpdev = NULL;
			mutex_unlock(&gpdev->lock);
			return ret;
		}
		gpdev->rx_done = qcom_glink_rx_done_supported(rpdev->ept);
	}

	gpdev->generation++;
	mutex_unlock(&gpdev->lock);

	spin_lock(&glink_pkt_endpoint_lock);
	hash_add_rcu(glink_pkt_endpoints, &gpdev->endpoint, (unsigned long)rpdev);
	spin_unlock(&glink_pkt_endpoint_lock);
	complete_all(&gpdev->ch_open);
	wake_up_interruptible(&gpdev->readq);

	return 0;
}

static void glink_pkt_rpdev_remove(struct rpmsg_device *rpdev)
{
	struct device_driver *drv = rpdev->dev.driver;
	struct rpmsg_driver *rpdrv = drv_to_rpdrv(drv);
	struct glink_pkt_device *gpdev = rpdrv_to_gpdev(rpdrv);

	GLINK_PKT_INFO("for %s by %s:%d ref_cnt[%d]\n",
			gpdev->ch_name, current->comm,
			task_pid_nr(current), refcount_read(&gpdev->refcount));
	/* Stop callbacks before draining buffers belonging to this endpoint. */
	spin_lock(&glink_pkt_endpoint_lock);
	hash_del_rcu(&gpdev->endpoint);
	spin_unlock(&glink_pkt_endpoint_lock);
	synchronize_rcu();
	mutex_lock(&gpdev->lock);
	reinit_completion(&gpdev->ch_open);
	glink_pkt_clear_queues(gpdev);
	gpdev->rpdev = NULL;
	mutex_unlock(&gpdev->lock);
	wake_up_interruptible(&gpdev->readq);
}

static int glink_pkt_register_locked(struct glink_pkt_device *gpdev)
{
	int ret;

	lockdep_assert_held(&gpdev->drv_lock);
	if (gpdev->drv_registered)
		return 0;
	ret = register_rpmsg_driver(&gpdev->drv);
	if (!ret)
		gpdev->drv_registered = true;
	return ret;
}

static void glink_pkt_unregister_locked(struct glink_pkt_device *gpdev)
{
	lockdep_assert_held(&gpdev->drv_lock);
	if (gpdev->drv_registered) {
		unregister_rpmsg_driver(&gpdev->drv);
		gpdev->drv_registered = false;
	}
}

static void glink_pkt_put_user(struct glink_pkt_device *gpdev)
{
	unsigned long flags;

	mutex_lock(&gpdev->drv_lock);
	refcount_dec(&gpdev->refcount);
	if (refcount_read(&gpdev->refcount) == 1) {
		mutex_lock(&gpdev->lock);
		if (gpdev->rpdev)
			glink_pkt_clear_queues(gpdev);
		mutex_unlock(&gpdev->lock);

		spin_lock_irqsave(&gpdev->queue_lock, flags);
		gpdev->sig_change = false;
		spin_unlock_irqrestore(&gpdev->queue_lock, flags);
		wake_up_interruptible(&gpdev->readq);

		if (gpdev->enable_ch_close)
			glink_pkt_unregister_locked(gpdev);
	}
	mutex_unlock(&gpdev->drv_lock);
	put_device(&gpdev->dev);
}

static int glink_pkt_open(struct inode *inode, struct file *file)
{
	struct glink_pkt_device *gpdev = cdev_to_gpdev(inode->i_cdev);
	unsigned long tout;
	long ret;

	mutex_lock(&gpdev->drv_lock);
	if (!gpdev->online) {
		mutex_unlock(&gpdev->drv_lock);
		return -ENODEV;
	}
	ret = glink_pkt_register_locked(gpdev);
	if (ret) {
		mutex_unlock(&gpdev->drv_lock);
		return ret;
	}
	refcount_inc(&gpdev->refcount);
	get_device(&gpdev->dev);
	mutex_unlock(&gpdev->drv_lock);

	tout = msecs_to_jiffies(READ_ONCE(gpdev->open_tout) * 1000);
	ret = wait_event_interruptible_timeout(gpdev->readq,
					       !READ_ONCE(gpdev->online) ||
					       completion_done(&gpdev->ch_open), tout);
	if (ret <= 0 || !READ_ONCE(gpdev->online)) {
		if (!READ_ONCE(gpdev->online))
			ret = -ENODEV;
		glink_pkt_put_user(gpdev);
		return ret ?: -ETIMEDOUT;
	}
	file->private_data = gpdev;
	return 0;
}

static int glink_pkt_release(struct inode *inode, struct file *file)
{
	glink_pkt_put_user(file->private_data);
	return 0;
}

/**
 * glink_pkt_read() - read() syscall for the glink_pkt device
 * @file:	Pointer to the file structure.
 * @buf:		Pointer to the userspace buffer.
 * @count:	Number bytes to read from the file.
 * @ppos:	Pointer to the position into the file.
 *
 * This function is used to Read the data from glink pkt device when
 * userspace client do a read() system call. All input arguments are
 * validated by the virtual file system before calling this function.
 */
static ssize_t glink_pkt_read(struct file *file,
			char __user *buf, size_t count, loff_t *ppos)
{
	struct glink_pkt_device *gpdev = file->private_data;
	struct sk_buff *skb = NULL;
	int ret = 0;
	int use;

	if (!count)
		return 0;
	if (!gpdev || refcount_read(&gpdev->refcount) == 1) {
		GLINK_PKT_ERR("invalid device handle\n");
		return -EINVAL;
	}

	if (mutex_lock_interruptible(&gpdev->lock))
		return -ERESTARTSYS;

	if (!completion_done(&gpdev->ch_open) || !gpdev->rpdev) {
		GLINK_PKT_INFO("%s channel in reset\n", gpdev->ch_name);
		mutex_unlock(&gpdev->lock);
		return -ENETRESET;
	}

	GLINK_PKT_INFO("begin for %s by %s:%d ref_cnt[%d], remaining[%lu], count[%lu]\n",
		       gpdev->ch_name, current->comm,
		       task_pid_nr(current), refcount_read(&gpdev->refcount),
			   gpdev->rdata_len, count);

	mutex_unlock(&gpdev->lock);

	/* Wait for data in the queue */
	spin_lock_irq(&gpdev->queue_lock);
	if (skb_queue_empty(&gpdev->queue) && !gpdev->rskb) {
		if (file->f_flags & O_NONBLOCK) {
			spin_unlock_irq(&gpdev->queue_lock);
			return -EAGAIN;
		}

		/* Wait until we get data or the endpoint goes away */
		ret = wait_event_interruptible_lock_irq(gpdev->readq,
							!skb_queue_empty(&gpdev->queue) ||
							!completion_done(&gpdev->ch_open),
							gpdev->queue_lock);
	}
	spin_unlock_irq(&gpdev->queue_lock);

	if (ret)
		return -ERESTARTSYS;

	if (!completion_done(&gpdev->ch_open))
		return -ENETRESET;

	if (mutex_lock_interruptible(&gpdev->lock))
		return -ERESTARTSYS;
	if (!completion_done(&gpdev->ch_open) || !gpdev->rpdev) {
		mutex_unlock(&gpdev->lock);
		return -ENETRESET;
	}

	mutex_lock(&gpdev->rskb_read_lock);
	spin_lock_irq(&gpdev->queue_lock);
	if (!gpdev->rskb) {
		gpdev->rskb = skb_dequeue(&gpdev->queue);
		if (!gpdev->rskb) {
			spin_unlock_irq(&gpdev->queue_lock);
			mutex_unlock(&gpdev->rskb_read_lock);
			mutex_unlock(&gpdev->lock);
			return 0;
		}
		gpdev->rdata = GLINK_PKT_RX(gpdev->rskb)->data;
		gpdev->rdata_len = GLINK_PKT_RX(gpdev->rskb)->len;
	}
	spin_unlock_irq(&gpdev->queue_lock);

	use = min_t(size_t, count, gpdev->rdata_len);

	if (copy_to_user(buf, gpdev->rdata, use)) {
		mutex_unlock(&gpdev->rskb_read_lock);
		mutex_unlock(&gpdev->lock);
		return -EFAULT;
	}

	spin_lock_irq(&gpdev->queue_lock);
	gpdev->rdata += use;
	gpdev->rdata_len -= use;

	if (!gpdev->fragmented_read || !gpdev->rdata_len) {
		skb = gpdev->rskb;

		gpdev->rskb = NULL;
		gpdev->rdata = NULL;
		gpdev->rdata_len = 0;
	}
	spin_unlock_irq(&gpdev->queue_lock);

	if (skb)
		glink_pkt_kfree_skb(gpdev, skb);
	mutex_unlock(&gpdev->rskb_read_lock);

	ret = use;
	GLINK_PKT_INFO("end for %s by %s:%d ret[%d], remaining[%lu]\n", gpdev->ch_name,
		       current->comm, task_pid_nr(current), ret, gpdev->rdata_len);

	mutex_unlock(&gpdev->lock);
	return ret;
}

/**
 * glink_pkt_write() - write() syscall for the glink_pkt device
 * @file:	Pointer to the file structure.
 * @buf:		Pointer to the userspace buffer.
 * @count:	Number bytes to read from the file.
 * @ppos:	Pointer to the position into the file.
 *
 * This function is used to write the data to glink pkt device when
 * userspace client do a write() system call. All input arguments are
 * validated by the virtual file system before calling this function.
 */
static ssize_t glink_pkt_write(struct file *file,
			const char __user *buf, size_t count, loff_t *ppos)
{
	struct glink_pkt_device *gpdev = file->private_data;
	void *kbuf;
	int ret;

	gpdev = file->private_data;
	if (!gpdev || refcount_read(&gpdev->refcount) == 1) {
		GLINK_PKT_ERR("invalid device handle\n");
		return -EINVAL;
	}

	GLINK_PKT_INFO("begin to %s buffer_size %zu\n", gpdev->ch_name, count);
	if (count > INT_MAX)
		return -EMSGSIZE;
	kbuf = vmemdup_user(buf, count);
	if (IS_ERR(kbuf))
		return PTR_ERR(kbuf);

	if (mutex_lock_interruptible(&gpdev->lock)) {
		ret = -ERESTARTSYS;
		goto free_kbuf;
	}
	if (!completion_done(&gpdev->ch_open) || !gpdev->rpdev) {
		GLINK_PKT_INFO("%s channel in reset\n", gpdev->ch_name);
		ret = -ENETRESET;
		goto unlock_ch;
	}

	if (file->f_flags & O_NONBLOCK)
		ret = rpmsg_trysend(gpdev->rpdev->ept, kbuf, count);
	else
		ret = rpmsg_send(gpdev->rpdev->ept, kbuf, count);

unlock_ch:
	mutex_unlock(&gpdev->lock);

free_kbuf:
	kvfree(kbuf);
	GLINK_PKT_INFO("finish to %s ret %d\n", gpdev->ch_name, ret);
	return ret < 0 ? ret : count;
}

/**
 * glink_pkt_poll() - poll() syscall for the glink_pkt device
 * @file:	Pointer to the file structure.
 * @wait:	pointer to Poll table.
 *
 * This function is used to poll on the glink pkt device when
 * userspace client do a poll() system call. All input arguments are
 * validated by the virtual file system before calling this function.
 */
static __poll_t glink_pkt_poll(struct file *file, poll_table *wait)
{
	struct glink_pkt_device *gpdev = file->private_data;
	__poll_t mask = 0;
	unsigned long flags;

	gpdev = file->private_data;
	if (!gpdev || refcount_read(&gpdev->refcount) == 1) {
		GLINK_PKT_ERR("invalid device handle\n");
		return POLLERR;
	}
	if (!completion_done(&gpdev->ch_open)) {
		GLINK_PKT_INFO("%s channel in reset\n", gpdev->ch_name);
		return POLLHUP | POLLPRI;
	}

	GLINK_PKT_INFO("Wait for pkt on channel:%s\n", gpdev->ch_name);
	poll_wait(file, &gpdev->readq, wait);

	mutex_lock(&gpdev->lock);

	if (!completion_done(&gpdev->ch_open) || !gpdev->rpdev) {
		GLINK_PKT_INFO("%s channel reset after wait\n", gpdev->ch_name);
		mutex_unlock(&gpdev->lock);
		return POLLHUP;
	}

	spin_lock_irqsave(&gpdev->queue_lock, flags);
	if (!skb_queue_empty(&gpdev->queue) || gpdev->rskb)
		mask |= POLLIN | POLLRDNORM;

	if (gpdev->sig_change)
		mask |= POLLPRI;
	spin_unlock_irqrestore(&gpdev->queue_lock, flags);

	mask |= rpmsg_poll(gpdev->rpdev->ept, file, wait);

	mutex_unlock(&gpdev->lock);

	GLINK_PKT_INFO("Exit channel:%s\n", gpdev->ch_name);

	return mask;
}

/**
 * glink_pkt_tiocmset() - set the signals for glink_pkt device
 * @gpdev:	Pointer to the glink_pkt device structure.
 * @cmd:		IOCTL command.
 * @arg:		Arguments to the ioctl call.
 *
 * This function is used to set the signals on the glink pkt device
 * when userspace client do a ioctl() system call with TIOCMBIS,
 * TIOCMBIC and TICOMSET.
 */
static int glink_pkt_tiocmset(struct glink_pkt_device *gpdev, unsigned int cmd,
			      int __user *arg)
{
	u32 set, clear, val;
	int ret;

	if (!strcmp(gpdev->edge, "slate"))
		return -ENOIOCTLCMD;

	ret = get_user(val, arg);
	if (ret)
		return ret;
	set = clear = 0;
	switch (cmd) {
	case TIOCMBIS:
		set = val;
		break;
	case TIOCMBIC:
		clear = val;
		break;
	case TIOCMSET:
		set = val;
		clear = ~val;
		break;
	}

	set &= TIOCM_DTR | TIOCM_RTS | TIOCM_CD | TIOCM_RI;
	clear &= TIOCM_DTR | TIOCM_RTS | TIOCM_CD | TIOCM_RI;
	GLINK_PKT_INFO("set[0x%x] clear[0x%x]\n", set, clear);

	return qcom_glink_set_signals(gpdev->rpdev->ept, set, clear);
}

/*
 * Keep the ZC ioctl layout, but map only private, zero-filled snapshots.
 * A GLINK intent can be reused as soon as RX_DONE is sent, including on
 * remote restart. Never give its pages to a VMA that can outlive the link.
 *
 * Slots are sparse and charged to the reader. They live until the last VMA
 * reference goes away. gpdev->lock serializes reservations and completions.
 */
struct glink_pkt_slot {
	struct page *page;
	unsigned long span;
};

struct glink_pkt_window {
	struct kref refs;
	struct xarray slots;
	u64 generation;
};

static void glink_pkt_window_free(struct kref *ref)
{
	struct glink_pkt_window *win = container_of(ref, struct glink_pkt_window, refs);
	struct glink_pkt_slot *slot;
	unsigned long i;

	xa_for_each(&win->slots, i, slot) {
		__free_page(slot->page);
		kfree(slot);
	}
	xa_destroy(&win->slots);
	kfree(win);
}

static void glink_pkt_vma_open(struct vm_area_struct *vma)
{
	struct glink_pkt_window *win = vma->vm_private_data;

	kref_get(&win->refs);
}

static void glink_pkt_vma_close(struct vm_area_struct *vma)
{
	struct glink_pkt_window *win = vma->vm_private_data;

	kref_put(&win->refs, glink_pkt_window_free);
}

static vm_fault_t glink_pkt_fault(struct vm_fault *vmf)
{
	struct glink_pkt_window *win = vmf->vma->vm_private_data;
	struct glink_pkt_slot *slot = xa_load(&win->slots, vmf->pgoff);

	if (!slot)
		return VM_FAULT_SIGBUS;
	get_page(slot->page);
	vmf->page = slot->page;
	return 0;
}

static const struct vm_operations_struct glink_pkt_vm_ops = {
	.open = glink_pkt_vma_open,
	.close = glink_pkt_vma_close,
	.fault = glink_pkt_fault,
};

static int glink_pkt_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct glink_pkt_window *win;

	if (vma->vm_flags & (VM_WRITE | VM_EXEC))
		return -EPERM;
	if (vma->vm_pgoff)
		return -EINVAL;

	win = kzalloc(sizeof(*win), GFP_KERNEL_ACCOUNT);
	if (!win)
		return -ENOMEM;
	xa_init(&win->slots);
	kref_init(&win->refs);
	vm_flags_clear(vma, VM_MAYWRITE | VM_MAYEXEC);
	vm_flags_set(vma, VM_DONTEXPAND | VM_DONTCOPY | VM_DONTDUMP);
	vma->vm_private_data = win;
	vma->vm_ops = &glink_pkt_vm_ops;
	return 0;
}

static void glink_pkt_slot_reset(struct glink_pkt_slot *slot)
{
	clear_highpage(slot->page);
	slot->span = 0;
}

static int glink_pkt_snapshot(struct glink_pkt_window *win, unsigned long first,
			      unsigned long capacity, const void *data, size_t len)
{
	unsigned long i, pages = DIV_ROUND_UP(len, PAGE_SIZE);
	struct glink_pkt_slot *slot;
	int ret;

	if (!len)
		return -EINVAL;
	if (pages > capacity || first > ULONG_MAX - (pages - 1))
		return -ENOSPC;

	/* Validate the entire interval before exposing a partial packet. */
	for (i = 0; i < pages; i++) {
		slot = xa_load(&win->slots, first + i);
		if (slot) {
			if (slot->span)
				return -EBUSY;
			continue;
		}

		slot = kzalloc(sizeof(*slot), GFP_KERNEL_ACCOUNT);
		if (!slot)
			return -ENOMEM;
		slot->page = alloc_page(GFP_KERNEL_ACCOUNT | __GFP_ZERO);
		if (!slot->page) {
			kfree(slot);
			return -ENOMEM;
		}
		ret = xa_insert(&win->slots, first + i, slot, GFP_KERNEL_ACCOUNT);
		if (ret) {
			__free_page(slot->page);
			kfree(slot);
			return ret;
		}
	}

	for (i = 0; i < pages; i++) {
		size_t n = min_t(size_t, len, PAGE_SIZE);

		slot = xa_load(&win->slots, first + i);
		slot->span = i ? ULONG_MAX : pages;
		memcpy(page_address(slot->page), data, n);
		flush_dcache_page(slot->page);
		data += n;
		len -= n;
	}
	return 0;
}

static int glink_pkt_snapshot_done(struct glink_pkt_window *win, unsigned long first)
{
	struct glink_pkt_slot *slot = xa_load(&win->slots, first);
	unsigned long i, pages;

	if (!slot || !slot->span || slot->span == ULONG_MAX)
		return -EINVAL;
	pages = slot->span;
	for (i = 0; i < pages; i++)
		glink_pkt_slot_reset(xa_load(&win->slots, first + i));
	return 0;
}

static int glink_pkt_mapped_rx(struct file *file, unsigned int cmd,
				struct glink_pkt_zerocopy_receive __user *arg)
{
	struct glink_pkt_device *gpdev = file->private_data;
	struct glink_pkt_zerocopy_receive zc;
	struct glink_pkt_window *win;
	struct glink_pkt_slot *slot;
	struct vm_area_struct *vma;
	unsigned long address, first, capacity, i, flags;
	struct sk_buff *skb;
	int ret;

	lockdep_assert_held(&gpdev->lock);
	if (!gpdev->rx_done)
		return -EINVAL;
	if (copy_from_user(&zc, arg, sizeof(zc)))
		return -EFAULT;
	address = zc.address;
	if (!PAGE_ALIGNED(address) || address != zc.address)
		return -EINVAL;

	mmap_read_lock(current->mm);
	vma = vma_lookup(current->mm, address);
	if (!vma || vma->vm_ops != &glink_pkt_vm_ops || vma->vm_file != file) {
		mmap_read_unlock(current->mm);
		return -EINVAL;
	}
	win = vma->vm_private_data;
	first = vma->vm_pgoff + ((address - vma->vm_start) >> PAGE_SHIFT);
	capacity = (vma->vm_end - address) >> PAGE_SHIFT;
	/* No mmap lock across allocation, user copy, or transport calls. */
	kref_get(&win->refs);
	mmap_read_unlock(current->mm);

	if (win->generation != gpdev->generation) {
		xa_for_each(&win->slots, i, slot)
			glink_pkt_slot_reset(slot);
		win->generation = gpdev->generation;
	}
	if (cmd == GLINK_PKT_IOCTL_ZC_DONE) {
		ret = glink_pkt_snapshot_done(win, first);
		goto out;
	}

	spin_lock_irqsave(&gpdev->queue_lock, flags);
	skb = skb_dequeue(&gpdev->queue);
	spin_unlock_irqrestore(&gpdev->queue_lock, flags);
	if (!skb) {
		ret = -EIO;
		goto out;
	}

	zc.offset = 0;
	zc.length = GLINK_PKT_RX(skb)->len;
	ret = glink_pkt_snapshot(win, first, capacity, GLINK_PKT_RX(skb)->data, zc.length);
	if (!ret && copy_to_user(arg, &zc, sizeof(zc))) {
		glink_pkt_snapshot_done(win, first);
		ret = -EFAULT;
	}
	if (ret) {
		spin_lock_irqsave(&gpdev->queue_lock, flags);
		skb_queue_head(&gpdev->queue, skb);
		spin_unlock_irqrestore(&gpdev->queue_lock, flags);
		wake_up_interruptible(&gpdev->readq);
	} else {
		glink_pkt_kfree_skb(gpdev, skb);
	}
out:
	kref_put(&win->refs, glink_pkt_window_free);
	return ret;
}

/**
 * glink_pkt_ioctl() - ioctl() syscall for the glink_pkt device
 * @file:	Pointer to the file structure.
 * @cmd:		IOCTL command.
 * @arg:		Arguments to the ioctl call.
 *
 * This function is used to ioctl on the glink pkt device when
 * userspace client do a ioctl() system call. All input arguments are
 * validated by the virtual file system before calling this function.
 */
static long glink_pkt_ioctl(struct file *file, unsigned int cmd,
			    unsigned long arg)
{
	struct glink_pkt_device *gpdev;
	unsigned long flags;
	int ret;

	gpdev = file->private_data;
	if (!gpdev || refcount_read(&gpdev->refcount) == 1) {
		GLINK_PKT_ERR("invalid device handle\n");
		return -EINVAL;
	}
	if (mutex_lock_interruptible(&gpdev->lock))
		return -ERESTARTSYS;

	if (!completion_done(&gpdev->ch_open) || !gpdev->rpdev) {
		GLINK_PKT_INFO("%s channel in reset\n", gpdev->ch_name);
		mutex_unlock(&gpdev->lock);
		return -ENETRESET;
	}

	switch (cmd) {
	case TIOCMGET:
		if (!strcmp(gpdev->edge, "slate")) {
			ret = -ENOIOCTLCMD;
			break;
		}

		spin_lock_irqsave(&gpdev->queue_lock, flags);
		gpdev->sig_change = false;
		spin_unlock_irqrestore(&gpdev->queue_lock, flags);

		ret = qcom_glink_get_signals(gpdev->rpdev->ept);
		if (ret >= 0)
			ret = put_user(ret, (int __user *)arg);

		break;
	case TIOCMSET:
	case TIOCMBIS:
	case TIOCMBIC:
		ret = glink_pkt_tiocmset(gpdev, cmd, (int __user *)arg);
		break;
	case GLINK_PKT_IOCTL_QUEUE_RX_INTENT:
		/* Return success to not break userspace client logic */
		ret = 0;
		break;
	case GLINK_PKT_IOCTL_ZC_RECV:
	case GLINK_PKT_IOCTL_ZC_DONE:
		ret = glink_pkt_mapped_rx(file, cmd, (void __user *)arg);
		break;
	default:
		GLINK_PKT_ERR("unrecognized ioctl command 0x%x\n", cmd);
		ret = -ENOIOCTLCMD;
	}

	mutex_unlock(&gpdev->lock);

	return ret;
}

static const struct file_operations glink_pkt_fops = {
	.owner = THIS_MODULE,
	.open = glink_pkt_open,
	.release = glink_pkt_release,
	.read = glink_pkt_read,
	.write = glink_pkt_write,
	.poll = glink_pkt_poll,
	.unlocked_ioctl = glink_pkt_ioctl,
	.mmap = glink_pkt_mmap,
	.compat_ioctl = glink_pkt_ioctl,
};

static ssize_t name_show(struct device *dev, struct device_attribute *attr,
			 char *buf)
{
	struct glink_pkt_device *gpdev = dev_to_gpdev(dev);

	return scnprintf(buf, RPMSG_NAME_SIZE, "%s\n", gpdev->ch_name);
}
static DEVICE_ATTR_RO(name);

static struct attribute *glink_pkt_device_attrs[] = {
	&dev_attr_name.attr,
	&dev_attr_open_timeout.attr,
	NULL,
};
ATTRIBUTE_GROUPS(glink_pkt_device);

/**
 * glink_pkt_parse_devicetree() - parse device tree binding for a subnode
 *
 * @np:		pointer to a device tree node
 * @gpdev:	pointer to GLINK PACKET device
 *
 * Return:	0 on success, standard Linux error codes on error.
 */
static int glink_pkt_parse_devicetree(struct device_node *np,
				      struct glink_pkt_device *gpdev)
{
	char *key;
	int ret;

	key = "qcom,glinkpkt-edge";
	ret = of_property_read_string(np, key, &gpdev->edge);
	if (ret < 0)
		goto error;

	key = "qcom,glinkpkt-ch-name";
	ret = of_property_read_string(np, key, &gpdev->ch_name);
	if (ret < 0)
		goto error;

	key = "qcom,glinkpkt-dev-name";
	ret = of_property_read_string(np, key, &gpdev->dev_name);
	if (ret < 0)
		goto error;

	key = "qcom,glinkpkt-enable-ch-close";
	gpdev->enable_ch_close = of_property_read_bool(np, key);

	key = "qcom,glinkpkt-fragmented-read";
	gpdev->fragmented_read = of_property_read_bool(np, key);

	GLINK_PKT_INFO(
	"Parsed %s:%s /dev/%s enable channel close:%d fragmented-read:%d\n",
		      gpdev->edge, gpdev->ch_name, gpdev->dev_name,
		      gpdev->enable_ch_close, gpdev->fragmented_read);

	return 0;

error:
	GLINK_PKT_ERR("%s: missing key: %s\n", __func__, key);
	return ret;
}

static void glink_pkt_release_device(struct device *dev)
{
	struct glink_pkt_device *gpdev = dev_to_gpdev(dev);

	GLINK_PKT_INFO("for %s by %s:%d ref_cnt[%d]\n",
		       gpdev->ch_name, current->comm,
		       task_pid_nr(current), refcount_read(&gpdev->refcount));

	of_node_put(gpdev->node);
	kfree(gpdev);
}

static int glink_pkt_init_rpmsg(struct glink_pkt_device *gpdev)
{
	struct rpmsg_driver *rpdrv = &gpdev->drv;
	struct device *dev = &gpdev->dev;
	struct rpmsg_device_id *match;
	char *drv_name;

	match = devm_kzalloc(dev, sizeof(*match) * 2, GFP_KERNEL);
	if (!match)
		return -ENOMEM;
	if (strscpy(match->name, gpdev->ch_name, RPMSG_NAME_SIZE) < 0)
		return -ENAMETOOLONG;

	drv_name = devm_kasprintf(dev, GFP_KERNEL,
				   "%s_%s", "glink_pkt", gpdev->dev_name);
	if (!drv_name)
		return -ENOMEM;

	rpdrv->probe = glink_pkt_rpdev_probe;
	rpdrv->remove = glink_pkt_rpdev_remove;
	rpdrv->callback = glink_pkt_rpdev_cb;
	rpdrv->id_table = match;
	rpdrv->drv.name = drv_name;

	return glink_pkt_register_locked(gpdev);
}

/**
 * glink_pkt_create_device() - Create glink packet device and add cdev
 * @parent:	pointer to the parent device of this glink packet device
 * @np:		pointer to device node this glink packet device represents
 *
 * return:	0 for success, Standard Linux errors
 */
static int glink_pkt_create_device(struct device *parent,
				   struct device_node *np)
{
	struct glink_pkt_device *gpdev;
	struct device *dev;
	int ret, minor;

	gpdev = kzalloc(sizeof(*gpdev), GFP_KERNEL);
	if (!gpdev)
		return -ENOMEM;

	minor = ida_simple_get(&glink_pkt_minor_ida, 0, num_glink_pkt_devs,
			     GFP_KERNEL);
	if (minor < 0) {
		kfree(gpdev);
		return minor;
	}

	dev = &gpdev->dev;

	ret = glink_pkt_parse_devicetree(np, gpdev);
	if (ret < 0) {
		GLINK_PKT_ERR("failed to parse dt ret:%d\n", ret);
		ida_simple_remove(&glink_pkt_minor_ida, minor);
		kfree(gpdev);
		return ret;
	}

	mutex_init(&gpdev->lock);
	mutex_init(&gpdev->drv_lock);
	mutex_init(&gpdev->rskb_read_lock);
	refcount_set(&gpdev->refcount, 1);
	init_completion(&gpdev->ch_open);

	/* Default open timeout for open is 120 sec */
	gpdev->open_tout = 120;
	gpdev->sig_change = false;
	gpdev->rx_done = false;

	spin_lock_init(&gpdev->queue_lock);

	gpdev->rskb = NULL;
	gpdev->rdata = NULL;
	gpdev->rdata_len = 0;

	skb_queue_head_init(&gpdev->queue);
	init_waitqueue_head(&gpdev->readq);

	gpdev->node = of_node_get(np);
	device_initialize(dev);
	dev->class = glink_pkt_class;
	dev->parent = parent;
	dev->groups = glink_pkt_device_groups;
	dev_set_drvdata(dev, gpdev);

	cdev_init(&gpdev->cdev, &glink_pkt_fops);
	gpdev->cdev.owner = THIS_MODULE;

	dev->devt = MKDEV(MAJOR(glink_pkt_major), minor);
	dev->release = glink_pkt_release_device;
	ret = dev_set_name(dev, "%s", gpdev->dev_name);
	if (ret)
		goto free_dev;

	mutex_lock(&gpdev->drv_lock);
	ret = glink_pkt_init_rpmsg(gpdev);
	mutex_unlock(&gpdev->drv_lock);
	if (ret)
		goto free_dev;

	ret = cdev_device_add(&gpdev->cdev, dev);
	if (ret) {
		mutex_lock(&gpdev->drv_lock);
		glink_pkt_unregister_locked(gpdev);
		mutex_unlock(&gpdev->drv_lock);
		goto free_dev;
	}

	list_add(&gpdev->port, &glink_pkt_ports);
	return 0;

free_dev:
	ida_simple_remove(&glink_pkt_minor_ida, minor);
	put_device(dev);
	return ret;
}

static void glink_pkt_deinit(void)
{
	struct glink_pkt_device *gpdev, *tmp;

	list_for_each_entry_safe(gpdev, tmp, &glink_pkt_ports, port) {
		list_del(&gpdev->port);
		mutex_lock(&gpdev->drv_lock);
		WRITE_ONCE(gpdev->online, false);
		glink_pkt_unregister_locked(gpdev);
		mutex_unlock(&gpdev->drv_lock);
		wake_up_interruptible(&gpdev->readq);
		cdev_device_del(&gpdev->cdev, &gpdev->dev);
		ida_simple_remove(&glink_pkt_minor_ida, MINOR(gpdev->dev.devt));
		put_device(&gpdev->dev);
	}
	class_destroy(glink_pkt_class);
	glink_pkt_class = NULL;
	unregister_chrdev_region(glink_pkt_major, num_glink_pkt_devs);
}

static int glink_pkt_probe(struct platform_device *pdev)
{
	struct device *dev = &pdev->dev;
	struct glink_pkt_device *gpdev;
	struct device_node *cn;
	int ret = -EBUSY;

	mutex_lock(&glink_pkt_probe_lock);
	if (glink_pkt_class)
		goto out;

	num_glink_pkt_devs = of_get_available_child_count(dev->of_node);
	if (!num_glink_pkt_devs) {
		ret = -ENODEV;
		goto out;
	}
	ret = alloc_chrdev_region(&glink_pkt_major, 0, num_glink_pkt_devs,
				  "glinkpkt");
	if (ret)
		goto out;
	glink_pkt_class = class_create("glinkpkt");
	if (IS_ERR(glink_pkt_class)) {
		ret = PTR_ERR(glink_pkt_class);
		glink_pkt_class = NULL;
		unregister_chrdev_region(glink_pkt_major, num_glink_pkt_devs);
		goto out;
	}

	for_each_available_child_of_node(dev->of_node, cn) {
		ret = glink_pkt_create_device(dev, cn);
		if (ret) {
			of_node_put(cn);
			glink_pkt_deinit();
			goto out;
		}
	}
	/* A partial probe must not leave even the first port accepting opens. */
	list_for_each_entry(gpdev, &glink_pkt_ports, port) {
		mutex_lock(&gpdev->drv_lock);
		WRITE_ONCE(gpdev->online, true);
		mutex_unlock(&gpdev->drv_lock);
	}
out:
	mutex_unlock(&glink_pkt_probe_lock);
	return ret;
}

static int glink_pkt_remove(struct platform_device *pdev)
{
	mutex_lock(&glink_pkt_probe_lock);
	glink_pkt_deinit();
	mutex_unlock(&glink_pkt_probe_lock);
	return 0;
}

static const struct of_device_id glink_pkt_match_table[] = {
	{ .compatible = "qcom,glinkpkt" },
	{},
};
MODULE_DEVICE_TABLE(of, glink_pkt_match_table);

static struct platform_driver glink_pkt_driver = {
	.probe = glink_pkt_probe,
	.remove = glink_pkt_remove,
	.driver = {
		.name = MODULE_NAME,
		.of_match_table = glink_pkt_match_table,
		.suppress_bind_attrs = true,
	},
};

static int __init glink_pkt_init(void)
{
	int ret;

	glink_pkt_ilctxt = ipc_log_context_create(GLINK_PKT_IPC_LOG_PAGE_CNT,
						  "glink_pkt", 0);
	ret = platform_driver_register(&glink_pkt_driver);
	if (ret && glink_pkt_ilctxt) {
		ipc_log_context_destroy(glink_pkt_ilctxt);
		glink_pkt_ilctxt = NULL;
	}
	return ret;
}

static void __exit glink_pkt_exit(void)
{
	/* Platform teardown unregisters every RPMSG driver first. Native
	 * endpoint destruction synchronizes both RX and signal callbacks.
	 */
	platform_driver_unregister(&glink_pkt_driver);
	ida_destroy(&glink_pkt_minor_ida);
	if (glink_pkt_ilctxt)
		ipc_log_context_destroy(glink_pkt_ilctxt);
}

module_init(glink_pkt_init);
module_exit(glink_pkt_exit);
MODULE_DESCRIPTION("MSM G-Link Packet Port");
MODULE_LICENSE("GPL");
