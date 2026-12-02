/* SPDX-License-Identifier: GPL-2.0-only */
typedef test_lock spinlock_t;
#define __SPIN_LOCK_UNLOCKED(name) TEST_LOCK_INIT
#define spin_lock_irqsave(lock, f) do { (f) = 0; lock_write(lock); } while (0)
#define spin_unlock_irqrestore(lock, f) do { (void)(f); unlock_write(lock); } while (0)
struct srcu_struct { test_lock gate; };
#define DEFINE_STATIC_SRCU(name) static struct srcu_struct name = { TEST_LOCK_INIT }
#define srcu_read_lock(domain) (lock_read(&(domain)->gate), 0)
#define srcu_read_unlock(domain, i) do { (void)(i); unlock_read(&(domain)->gate); } while (0)

static test_event draining, entered, finish, removed;
static void synchronize_srcu(struct srcu_struct *domain)
{
	event_set(&draining);
	lock_write(&domain->gate);
	unlock_write(&domain->gate);
}

struct platform_class_buckchg_ops {
	int (*get_online)(void *data, int *value);
	int (*get_usb_sns_volt)(void *data, int *value);
};

/* PRODUCTION */

static int owner, wrong;
static int online(void *data, int *out)
{
	assert(data == &owner);
	event_set(&entered);
	event_wait(&finish);
	*out = 42;
	return -EIO;
}
static int usb(void *data, int *out)
{
	assert(data == &owner);
	*out = 4700;
	return 0;
}
static struct platform_class_buckchg_ops ops = { online, usb }, foreign;
static void reader(void *arg)
{
	int result;
	(void)arg;
	assert(platform_class_buckchg_ops_get_online(0, &result) == -EIO);
	assert(result == 42);
}
static void detach(void *arg)
{
	(void)arg;
	assert(!platform_class_buckchg_ops_unregister(0, &owner, &ops));
	event_set(&removed);
}
int main(void)
{
	test_thread read_thread, unregister_thread;
	int out = 0;
	event_init(&draining); event_init(&entered); event_init(&finish); event_init(&removed);
	assert(platform_class_buckchg_ops_register(2, &owner, &ops) == -EINVAL);
	assert(!platform_class_buckchg_ops_register(0, &owner, &ops));
	assert(platform_class_buckchg_ops_register(0, &wrong, &foreign) == -EBUSY);
	assert(platform_class_buckchg_ops_unregister(0, &wrong, &ops) == -ENOENT);
	assert(platform_class_buckchg_ops_unregister(0, &owner, &foreign) == -ENOENT);
	assert(!platform_class_buckchg_ops_get_usb_sns_volt(0, &out) && out == 4700);
	thread_create(&read_thread, reader, NULL); event_wait(&entered);
	thread_create(&unregister_thread, detach, NULL); event_wait(&draining);
	assert(!event_ready(&removed));
	assert(!platform_class_buckchg_ops_register(0, &wrong, &foreign));
	event_set(&finish); thread_join(read_thread); thread_join(unregister_thread);
	assert(platform_class_buckchg_ops_get_online(0, &out) < 0);
	assert(!platform_class_buckchg_ops_unregister(0, &wrong, &foreign));
	event_destroy(&draining); event_destroy(&entered); event_destroy(&finish); event_destroy(&removed);
	return 0;
}
