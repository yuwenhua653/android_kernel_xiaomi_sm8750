/* SPDX-License-Identifier: GPL-2.0-only */
typedef unsigned char u8;
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#define __rcu
#define DEFINE_STATIC_SRCU(name) static test_lock name = TEST_LOCK_INIT
#define srcu_read_lock(lock) (lock_read(lock), 0)
#define srcu_read_unlock(lock, idx) ((void)(idx), unlock_read(lock))
#define kmalloc(size, flags) malloc(size)
#define kfree(ptr) free(ptr)

static test_event draining;
static bool watch_drain;
static void synchronize_srcu(test_lock *domain)
{
	if (watch_drain)
		event_set(&draining);
	lock_write(domain);
	unlock_write(domain);
}

struct fuelguage_info;
static test_lock publication = TEST_LOCK_INIT;
static struct fuelguage_info *load_fg(struct fuelguage_info **slot)
{
	struct fuelguage_info *fg;
	lock_read(&publication);
	fg = *slot;
	unlock_read(&publication);
	return fg;
}

static void publish_fg(struct fuelguage_info **slot, struct fuelguage_info *fg)
{
	lock_write(&publication);
	*slot = fg;
	unlock_write(&publication);
}

#define srcu_dereference(p, lock) load_fg(&(p))
#define rcu_dereference_protected(p, cond) load_fg(&(p))
#define rcu_access_pointer(p) load_fg(&(p))
#define rcu_assign_pointer(p, v) publish_fg(&(p), v)
#define RCU_INIT_POINTER(p, v) publish_fg(&(p), v)

static ssize_t strscpy(char *dst, const char *src, size_t size)
{
	size_t len = strlen(src);
	if (len >= size)
		return -E2BIG;
	memcpy(dst, src, len + 1);
	return (ssize_t)len;
}

/* PRODUCTION */

static test_event entered, finish, removed;
static int owner, other;
static char name[] = "test-gauge";
static int level2(void *data, int *out)
{
	assert(data == &owner);
	*out = 2;
	return 0;
}

static int get_name(void *data, const char **out)
{
	assert(data == &owner);
	*out = name;
	return 0;
}

static int read_soc(void *data)
{
	assert(data == &owner);
	event_set(&entered);
	event_wait(&finish);
	return 73;
}

static struct fuelguage_ic_ops ops = {
	.fg_ic_get_soc = read_soc,
	.fg_ic_get_count_level2 = level2,
	.fg_ic_get_device_name = get_name,
};

static void read_thread(void *unused)
{
	(void)unused;
	assert(platform_fg_ops_get_soc(FG_IC_MASTER) == 73);
}

static void remove_thread(void *unused)
{
	(void)unused;
	assert(!platform_fg_ic_ops_unregister(FG_IC_MASTER, &owner, &ops));
	event_set(&removed);
}

int main(void)
{
	char saved[32];
	int count = -1;
	test_thread reader, remover;

	assert(!platform_fg_ic_ops_register(FG_IC_MASTER, &owner, &ops));
	assert(platform_fg_ic_ops_register(FG_IC_MASTER, &other, &ops) == -EBUSY);
	assert(platform_fg_ic_ops_unregister(FG_IC_MASTER, &other, &ops) == -ENOENT);
	assert(!platform_fg_ops_get_count_level2(FG_IC_MASTER, &count) && count == 2);
	assert(platform_fg_ops_get_count_level1(FG_IC_MASTER, &count) == -EOPNOTSUPP);
	assert(platform_fg_ops_copy_device_name(FG_IC_MASTER, saved, sizeof(saved)) == saved);
	name[0] = 'X';
	assert(!strcmp(saved, "test-gauge"));
	assert(!platform_fg_ops_copy_cell_name(FG_IC_MASTER, saved, sizeof(saved)));

	event_init(&entered);
	event_init(&finish);
	event_init(&draining);
	event_init(&removed);
	watch_drain = true;
	thread_create(&reader, read_thread, NULL);
	event_wait(&entered);
	thread_create(&remover, remove_thread, NULL);
	event_wait(&draining);
	assert(!event_ready(&removed));
	assert(!rcu_access_pointer(g_fg_ic_ops[FG_IC_MASTER]));
	event_set(&finish);
	thread_join(reader);
	thread_join(remover);
	assert(event_ready(&removed));
	watch_drain = false;
	assert(platform_fg_ops_get_soc(FG_IC_MASTER) == -EOPNOTSUPP);
	event_destroy(&removed);
	event_destroy(&draining);
	event_destroy(&finish);
	event_destroy(&entered);
	return 0;
}
