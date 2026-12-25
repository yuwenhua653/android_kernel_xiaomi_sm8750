// SPDX-License-Identifier: GPL-2.0-only
/* Synchronous resource ledger for failure paths. No physical IRQs or RPMSG traffic. */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdbool.h>
#include <sys/types.h>

#define __init
#define __exit
#define MODULE_LICENSE(...)
#define MODULE_DESCRIPTION(...)
#define MODULE_SOFTDEP(...)
#define module_init(f)
#define module_exit(f)
#define module_platform_driver(d)
#define GFP_KERNEL 0
#define THIS_MODULE 1
#define EPROBE_DEFER 517
#define NOTIFY_DONE 0
#define QCOM_SSR_BEFORE_SHUTDOWN 1
#define QCOM_SSR_AFTER_POWERUP 2
#define PM_SUSPEND_PREPARE 3
#define PM_POST_SUSPEND 4
#define IRQF_ONESHOT 1
#define IRQF_TRIGGER_RISING 2
#define IRQF_TRIGGER_FALLING 4
#define IRQF_NO_SUSPEND 8
#define IRQ_HANDLED 1
#define POLLIN 1
#define POLLERR 8
#define POLLHUP 16
#define POLLRDHUP 32
#define BIT(n) (1U << (n))
#define WRITE_ONCE(k,v) ((k) = (v))
#define READ_ONCE(k) (k)
#define IS_ERR_VALUE(x) ((unsigned long)(x) >= (unsigned long)-4095)
#define IS_ERR(p) IS_ERR_VALUE(p)
#define IS_ERR_OR_NULL(p) (!(p) || IS_ERR(p))
#define PTR_ERR(p) ((long)(p))
#define ERR_PTR(x) ((void *)(long)(x))
static void quiet(const char *fmt, ...) {}
#define pr_err quiet
#define pr_debug(...) ((void)0)
#define ipc_log_string(...) ((void)0)
#define dev_err_probe(dev,e,...) (e)
#define container_of(p,t,m) ((t *)((char *)(p) - offsetof(t,m)))
#define DEFINE_MUTEX(n) int n
#define mutex_init(l) (*(l) = 0)
#define mutex_lock(l) assert(!(*(l))++)
#define mutex_unlock(l) assert(!--(*(l)))
#define lockdep_assert_held(l) assert(*(l) == 1)
#define spin_lock_init mutex_init
#define spin_lock_irqsave(l,f) do { (f) = 1; mutex_lock(l); } while (0)
#define spin_unlock_irqrestore(l,f) do { assert(f); mutex_unlock(l); } while (0)
#define init_waitqueue_head(w) (*(w) = 0)
#define wake_up_interruptible(w) (++*(w))
#define poll_wait(...) ((void)0)
typedef int spinlock_t;
typedef int wait_queue_head_t;
typedef int irqreturn_t;
typedef unsigned int __poll_t;
typedef int poll_table;

static int fail_at, calls, memory, objects, classes, cdevs, logs, regions;
static int links, irqs, notifiers, pm, wakeups, states, updates, events;
static int nr_ports = 2, node_refs, minors, registrations;
static unsigned int awake;
static bool inject(void) { return ++calls == fail_at; }
static void *kzalloc(size_t size, int flags)
{
	if (inject()) return NULL;
	memory++;
	return calloc(1, size);
}
static void kfree(void *object)
{
	assert(object && --memory >= 0);
	free(object);
}

struct list_head { struct list_head *next, *prev; };
#define INIT_LIST_HEAD(h) ((h)->next = (h)->prev = (h))
static void list_add(struct list_head *entry, struct list_head *list)
{
	entry->next = list->next;
	entry->prev = list;
	entry->next->prev = entry;
	list->next = entry;
}
static void list_del(struct list_head *entry)
{
	entry->next->prev = entry->prev;
	entry->prev->next = entry->next;
}
#define list_for_each_entry_safe(e,t,h,m) \
	for (struct list_head *it = (h)->next, *n; \
	     it != (h) && ((e) = container_of(it, __typeof__(*(e)), m)) && \
	     ((n = it->next), ((t) = NULL), (void)(t), 1); it = n)
#define list_for_each_entry(e,h,m) \
	for (struct list_head *it = (h)->next; \
	     it != (h) && ((e) = container_of(it, __typeof__(*(e)), m)); it = it->next)
struct notifier_block {
	int (*notifier_call)(struct notifier_block *, unsigned long, void *);
	int priority;
};
struct device_node { int index; };
static struct device_node nodes[] = { {0}, {1} };
#define of_get_available_child_count(n) nr_ports
#define for_each_available_child_of_node(n,p) for (p = nodes; p < nodes + nr_ports && (++node_refs); ++p, --node_refs)
static struct device_node *of_node_get(struct device_node *node) { node_refs++; return node; }
static void of_node_put(struct device_node *node) { assert(--node_refs >= 0); }
static int of_property_read_string(struct device_node *node, const char *key, const char **value)
{
	if (inject()) return -EINVAL;
	*value = !strcmp(key, "label") ? "spss" : "qsee_ipc_irq_spss";
	return 0;
}
static int of_irq_get(struct device_node *node, int index)
{
	return inject() ? -EPROBE_DEFER : 4 + node->index;
}
#define of_irq_get_byname(node,name) of_irq_get(node,0)
struct irq_data { int type; };
static struct irq_data *irq_get_irq_data(int irq)
{
	static struct irq_data data = { 1 };
	return inject() ? NULL : &data;
}
#define irqd_get_trigger_type(d) ((d)->type)
struct class { int value; };
struct device {
	struct device *parent;
	struct class *class;
	struct device_node *of_node;
	void (*release)(struct device *);
	dev_t devt;
	int refs;
	const char *name;
	const void *groups;
	void *private[4];
	int allocations;
};
struct platform_device { struct device dev; };
struct of_device_id { const char *compatible; };
struct platform_driver {
	int (*probe)(struct platform_device *);
	int (*remove)(struct platform_device *);
	struct { const char *name; const struct of_device_id *of_match_table; } driver;
};
static int platform_driver_register(struct platform_driver *p)
{
	if (inject()) return -EIO;
	registrations++;
	return 0;
}
#define platform_driver_unregister(p) assert(!--registrations)
static void *ipc_log_context_create(int n, const char *name, int flags)
{
	logs++;
	return &logs;
}
#define ipc_log_context_destroy(p) assert((p) == &logs && ! --logs)
static struct class *class_create(const char *name)
{
	static struct class instance;
	if (inject()) return ERR_PTR(-ENOMEM);
	assert(!classes++);
	return &instance;
}
#define class_destroy(c) assert(! --classes && !(cdevs))
#define MAJOR(n) ((n) >> 20)
#define MINOR(n) ((n) & ((1U << 20)-1))
#define MKDEV(maj,min) (((maj) << 20) | (min))
#define BASE MKDEV(240U,0)
static int alloc_chrdev_region(dev_t *dev, int minor, int count, const char *name)
{
	if (inject()) return -ENOSPC;
	assert(count == nr_ports && !regions++);
	*dev = BASE;
	return 0;
}
#define unregister_chrdev_region(d,c) assert((d) == BASE && (c) == nr_ports && ! --regions)
struct cdev { int owner; };
struct inode { struct cdev *i_cdev; };
struct file { void *private_data; };
struct file_operations {
	int owner;
	int (*open)(struct inode *, struct file *);
	int (*release)(struct inode *, struct file *);
	__poll_t (*poll)(struct file *, poll_table *);
};
#define cdev_init(c,ops) ((void)(ops))
#define dev_set_drvdata(dev,d) ((void)0)
static int cdev_device_add(struct cdev *cdev, struct device *dev)
{
	assert(dev->release && dev->name && dev->refs == 1 && cdev->owner == 1);
	if (inject()) return -EIO;
	cdevs++;
	return 0;
}
#define cdev_device_del(c,d) assert(--cdevs >= 0)
static int dev_set_name(struct device *dev, const char *format, const char *name)
{
	if (inject()) return -EINVAL;
	dev->name = name;
	return 0;
}
#define dev_name(d) ((d)->name)
static void device_initialize(struct device *d) { objects++; d->refs = 1; }
static void get_device(struct device *d) { assert(d->refs++ > 0); }
static void put_device(struct device *d)
{
	assert(d->refs > 0);
	if (--d->refs) return;
	assert(--objects >= 0);
	while (d->allocations) kfree(d->private[--d->allocations]);
	d->release(d);
}
static void *qcom_register_ssr_notifier(const char *name, struct notifier_block *nb)
{
	if (inject()) return ERR_PTR(-EIO);
	notifiers++;
	return nb;
}
#define qcom_unregister_ssr_notifier(h,n) assert((h) == (n) && --notifiers >= 0)
static void *owners[8];
static int request_irq(int irq, irqreturn_t (*isr)(int,void *), int type, const char *name, void *p)
{
	if (inject()) return -EBUSY;
	assert(!owners[irq] && type == 1);
	owners[irq] = p;
	irqs++;
	return 0;
}
static void free_irq(int irq, void *owner)
{
	assert(owners[irq] == owner && --irqs >= 0);
	owners[irq] = NULL;
}

struct qcom_smem_state { int reserved; };
struct wakeup_source { int reserved; };
static struct qcom_smem_state state;
static struct wakeup_source source;
static struct notifier_block *pm_nb;
static void *irq_arg;
static void (*actions[12])(void *);
static void *params[12];
static int depth;
static void push(void (*action)(void *), void *param)
{
	actions[depth] = action;
	params[depth++] = param;
}
static void unwind(void)
{
	while (depth) {
		depth--;
		actions[depth](params[depth]);
	}
}
static void *devm_kzalloc(struct device *d, size_t size, int flags)
{
	void *p = kzalloc(size, flags);
	if (p && d->release) d->private[d->allocations++] = p;
	else if (p) push(kfree, p);
	return p;
}
static void drop_state(void *p) { assert(!pm && !irqs && --states == 0); }
static struct qcom_smem_state *devm_qcom_smem_state_get(struct device *d, void *id, unsigned int *bit)
{
	if (inject()) return ERR_PTR(-EPROBE_DEFER);
	*bit = 0;
	states++;
	push(drop_state, &state);
	return &state;
}
static int qcom_smem_state_update_bits(struct qcom_smem_state *s, unsigned int mask, unsigned int val)
{
	assert(s == &state && states && mask == BIT(12) && (val == 0 || val == BIT(12)));
	if (inject()) return -EIO;
	awake = val;
	updates++;
	return 0;
}
static struct wakeup_source *wakeup_source_register(struct device *d, const char *name)
{
	if (inject()) return NULL;
	wakeups++;
	return &source;
}
#define wakeup_source_unregister(p) assert(!irqs && !pm && (p) == &source && --wakeups == 0)
#define __pm_wakeup_event(w,ms) do { assert((w) == &source && (ms) == 200); events++; } while (0)
static int devm_add_action_or_reset(struct device *d, void (*action)(void *), void *param)
{
	if (inject()) { action(param); return -ENOMEM; }
	push(action, param);
	return 0;
}
static void stop_irq(void *p)
{
	assert(p == irq_arg && !pm && wakeups && --irqs == 0);
	irq_arg = NULL;
}
static int devm_request_threaded_irq(struct device *d, int irq, void *handler,
		irqreturn_t (*cb)(int,void *), unsigned int flags, const char *name, void *p)
{
	assert(flags == 15 && irq > 0);
	if (inject()) return -EIO;
	irq_arg = p;
	irqs++;
	push(stop_irq, p);
	return 0;
}
static int register_pm_notifier(struct notifier_block *nb)
{
	if (inject()) return -ENODEV;
	pm_nb = nb;
	pm++;
	return 0;
}
#define unregister_pm_notifier(n) assert((n) == pm_nb && --pm == 0)

/* SLEEP */
/* BRIDGE */

struct rpmsg_driver {
	void (*probe)(void), (*remove)(void), (*callback)(void);
	void *id_table;
	struct { char *name; } drv;
};
#define RPMSG_NAME_SIZE 32
struct rpmsg_device_id { char name[RPMSG_NAME_SIZE]; };
struct glink_pkt_device {
	struct device dev;
	struct cdev cdev;
	struct device_node *node;
	struct list_head port;
	struct rpmsg_driver drv;
	const char *dev_name, *ch_name;
	int lock, drv_lock, rskb_read_lock, refcount, ch_open, open_tout, sig_change;
	int rx_done, queue_lock, queue, pending, readq, rdata_len;
	bool enable_ch_close, drv_registered, online;
	void *rskb, *rdata, *rpdev;
};
static int glink_pkt_probe_lock, num_glink_pkt_devs, glink_pkt_minor_ida;
static dev_t glink_pkt_major;
static struct class *glink_pkt_class;
static struct list_head glink_pkt_ports;
#define GLINK_PKT_INFO(...) ((void)0)
#define GLINK_PKT_ERR(...) ((void)0)
#define glink_pkt_device_groups NULL
static const struct file_operations glink_pkt_fops = {};
#define cdev_to_gpdev(c) container_of(c,struct glink_pkt_device,cdev)
#define dev_to_gpdev(d) container_of(d,struct glink_pkt_device,dev)
#define refcount_set(p,val) (*(p) = (val))
#define refcount_read(p) (*(p))
#define refcount_inc(p) (++*(p))
#define refcount_dec(p) (--*(p))
#define init_completion(p) (*(p) = 0)
#define completion_done(p) (*(p))
#define skb_queue_head_init(p) (*(p) = 0)
#define msecs_to_jiffies(m) (m)
#define wait_event_interruptible_timeout(q,cond,t) ((cond) ? (long)(t) : 0L)
#define devm_kasprintf(d,g,fmt,a,b) devm_kzalloc(d,32,g)
#define strscpy(d,s,n) snprintf(d,n,"%s",s)
static int ida_simple_get(int *pool, int start, int max, int f)
{
	if (inject()) return -ENOSPC;
	for (int i = start; i < max; i++)
		if (!(*pool & (1 << i))) { *pool |= 1 << i; minors++; return i; }
	return -ENOSPC;
}
static void ida_simple_remove(int *pool, int minor)
{
	assert(*pool & (1 << minor));
	*pool &= ~(1 << minor);
	minors--;
}
static int glink_pkt_parse_devicetree(struct device_node *np, struct glink_pkt_device *gpdev)
{
	if (inject()) return -EINVAL;
	gpdev->dev_name = "at_mdm0";
	gpdev->ch_name = "DS";
	gpdev->enable_ch_close = true;
	return 0;
}
static void glink_pkt_rpdev_probe(void) {}
static void glink_pkt_rpdev_remove(void) {}
static void glink_pkt_rpdev_cb(void) {}
static void glink_pkt_clear_queues(struct glink_pkt_device *port) { assert(port->lock); }
static int register_rpmsg_driver(struct rpmsg_driver *drv)
{
	if (inject()) return -EIO;
	links++;
	return 0;
}
#define unregister_rpmsg_driver(d) assert(--links >= 0)

/* PACKET */

static void released(void)
{
	assert(!classes && !regions && !cdevs && !objects && !links && !minors);
	assert(!notifiers && !irqs && !pm && !wakeups && !depth && !states && !memory);
	assert(!logs && !registrations && !node_refs);
}

static void test_sleep(struct platform_device *pdev)
{
	int steps;

	calls = 0;
	assert(!smp2p_sleepstate_driver.probe(pdev));
	steps = calls;
	assert(steps == 9);
	assert(awake == BIT(12) && pm && wakeups && states && irqs);
	pm_nb->notifier_call(pm_nb, PM_SUSPEND_PREPARE, NULL);
	assert(!awake);
	pm_nb->notifier_call(pm_nb, PM_POST_SUSPEND, NULL);
	assert(awake == BIT(12) && updates == 3);
	assert(smp2p_sleepstate_handler(4, irq_arg) == IRQ_HANDLED && events == 1);
	unwind();
	released();
	for (fail_at = 1; fail_at <= steps; ++fail_at) {
		calls = 0;
		updates = 0;
		assert(smp2p_sleepstate_probe(pdev) < 0 && !updates);
		unwind();
		released();
	}
	fail_at = 0;
}

static void test_bridge(struct platform_device *pdev)
{
	struct qiib_dev *p;
	struct file file = {};
	struct inode inode = {};
	int steps;

	calls = 0;
	assert(!qsee_ipc_irq_bridge_init());
	assert(!qsee_ipc_irq_bridge_driver.probe(pdev));
	steps = calls;
	assert(steps == 22);
	assert(qsee_ipc_irq_bridge_probe(pdev) == -EBUSY);
	p = owners[4];
	inode.i_cdev = &p->cdev;
	assert(!qiib_fops.open(&inode, &file));
	assert(!qiib_poll(&file, NULL));
	qiib_irq_handler(4, p);
	assert(qiib_poll(&file, NULL) == POLLIN && !qiib_poll(&file, NULL));
	p->nb.notifier_call(&p->nb, QCOM_SSR_BEFORE_SHUTDOWN, NULL);
	assert(qiib_poll(&file, NULL) == POLLRDHUP);
	p->nb.notifier_call(&p->nb, QCOM_SSR_AFTER_POWERUP, NULL);
	assert(!qiib_poll(&file, NULL));
	qsee_ipc_irq_bridge_remove(pdev);
	assert(!irqs && !notifiers && objects == 1);
	assert(qiib_poll(&file, NULL) == (POLLHUP | POLLERR));
	assert(qiib_open(&inode, &file) == -ENODEV);
	assert(!qiib_release(&inode, &file));
	qsee_ipc_irq_bridge_exit();
	released();
	for (fail_at = 1; fail_at <= steps; ++fail_at) {
		calls = 0;
		if (!qsee_ipc_irq_bridge_init()) {
			assert(qsee_ipc_irq_bridge_probe(pdev) < 0);
			qsee_ipc_irq_bridge_exit();
		}
		released();
	}
	fail_at = 0;
}

static void test_packet(struct platform_device *pdev)
{
	struct file file = {};
	struct inode inode;
	struct glink_pkt_device *p;
	int steps;

	INIT_LIST_HEAD(&glink_pkt_ports);
	calls = 0;
	assert(!glink_pkt_probe(pdev));
	steps = calls;
	assert(steps == 18);
	assert(glink_pkt_probe(pdev) == -EBUSY);
	p = container_of(glink_pkt_ports.next, struct glink_pkt_device, port);
	inode.i_cdev = &p->cdev;
	assert(glink_pkt_open(&inode, &file) == -ETIMEDOUT && links == 1);
	p->ch_open = 1;
	assert(!glink_pkt_open(&inode, &file) && links == 2);
	assert(!glink_pkt_remove(pdev) && !links && objects == 1);
	assert(glink_pkt_open(&inode, &file) == -ENODEV);
	assert(!glink_pkt_release(&inode, &file));
	released();
	for (fail_at = 1; fail_at <= steps; ++fail_at) {
		calls = 0;
		assert(glink_pkt_probe(pdev) < 0);
		released();
	}
	fail_at = 0;
}

int main(void)
{
	struct platform_device device = { .dev.of_node = nodes };
	test_sleep(&device);
	test_bridge(&device);
	test_packet(&device);
	return 0;
}
