/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
typedef uint32_t u32;
#define BIT(n) (1UL << (n))
#define __rcu
#define DEFINE_STATIC_SRCU(name) static test_lock name = TEST_LOCK_INIT
#define srcu_read_lock(domain) (lock_read(domain), 0)
#define srcu_read_unlock(domain, idx) ((void)(idx), unlock_read(domain))
#define kmalloc(size, flags) malloc(size)
#define kfree free

static test_event in_grace;
static void synchronize_srcu(test_lock *domain)
{
	event_set(&in_grace);
	lock_write(domain);
	unlock_write(domain);
}
struct part;
static test_lock publication = TEST_LOCK_INIT;
static struct part *load_slot(struct part **p)
{
	struct part *value;
	lock_read(&publication);
	value = *p;
	unlock_read(&publication);
	return value;
}
static void store_slot(struct part **p, struct part *value)
{
	lock_write(&publication);
	*p = value;
	unlock_write(&publication);
}
#define srcu_dereference(p, d) load_slot(&(p))
#define rcu_dereference_protected(p, condition) load_slot(&(p))
#define rcu_access_pointer(p) load_slot(&(p))
#define rcu_assign_pointer(p, v) store_slot(&(p), v)
#define RCU_INIT_POINTER(p, v) store_slot(&(p), v)

struct device { void *data; };
static struct device files[3];
static int ncreate, nremove, fail_on;
static int snapshot[3];
static struct device *make_file(void)
{
	ncreate++;
	return ncreate == fail_on ? NULL : &files[ncreate - 1];
}
static void del_file(struct device *dev)
{
	assert(dev && dev->data);
	snapshot[nremove++] = *(int *)dev->data;
}
#define mca_sysfs_init_attrs(...) ((void)0)
#define mca_sysfs_create_group(cls, name, attrs) make_file()
#define mca_sysfs_remove_group(cls, dev, attrs) del_file(dev)
#define dev_set_drvdata(dev, value) ((dev)->data = (value))
/* PRODUCTION */

static test_event entered, proceed, removed;
static int owner, other;
static int callback(bool en, void *data)
{
	assert(en && data == &owner);
	event_set(&entered);
	event_wait(&proceed);
	return 81;
}
static struct part_ops ops = { .option = callback };
static void read_thread(void *unused)
{
	(void)unused;
	assert(set_option(0, true) == 81);
}
static void remove_thread(void *unused)
{
	(void)unused;
	assert(unregister_ops(0, &ops, &owner) == 0);
	event_set(&removed);
}
int main(void)
{
	struct class_dev dev = { 0 };
	test_thread rd, rm;
	event_init(&in_grace);
	event_init(&entered);
	event_init(&proceed);
	event_init(&removed);
	assert(register_ops(class_max, &ops, &owner) < 0);
	assert(register_ops(0, &ops, &owner) == 0);
	assert(register_ops(0, &ops, &other) == -EBUSY);
	assert(unregister_ops(0, &ops, &other) == -ENOENT);
	thread_create(&rd, read_thread, NULL);
	event_wait(&entered);
	thread_create(&rm, remove_thread, NULL);
	event_wait(&in_grace);
	assert(!event_ready(&removed));
	assert(!rcu_access_pointer(platform_slots[0]));
	assert(register_ops(0, &ops, &other) == 0);
	event_set(&proceed);
	thread_join(rd);
	thread_join(rm);
	assert(unregister_ops(0, &ops, &owner) == -ENOENT);
	assert(!unregister_ops(0, &ops, &other));
	assert(set_option(0, true) < 0);
	event_destroy(&in_grace);
	event_destroy(&entered);
	event_destroy(&proceed);
	event_destroy(&removed);

	dev.dev_count = 2;
	dev.dir_list[0] = "chip-slave";
	dev.dir_list[1] = "chip-master";
	fail_on = 2;
	assert(registry_add_groups(&dev) == -ENODEV && nremove == 1 && snapshot[0] == 1);
	registry_remove_groups(&dev);
	assert(nremove == 1);
	ncreate = nremove = fail_on = 0;
	dev.dir_list[1] = "chip-master-slave";
	assert(registry_add_groups(&dev) == -EINVAL && nremove == 1);
	ncreate = nremove = 0;
	dev.dir_list[1] = "other-slave";
	assert(registry_add_groups(&dev) == -EINVAL && nremove == 1);
	ncreate = nremove = 0;
	dev.dir_list[1] = "chip-master";
	assert(!registry_add_groups(&dev));
	registry_remove_groups(&dev);
	assert(nremove == 2 && snapshot[0] == 1 && snapshot[1] == 0);
	return 0;
}
