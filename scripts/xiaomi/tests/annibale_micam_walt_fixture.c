/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint64_t u64;
/* CALLBACK TYPE */

static test_lock readers = TEST_LOCK_INIT, publication = TEST_LOCK_INIT;
static test_event entered, release_reader, draining, detached;
static int watch_grace;

static micam_cpu_cycles_calibration_f replace_hook(micam_cpu_cycles_calibration_f *p,
		micam_cpu_cycles_calibration_f next)
{
	micam_cpu_cycles_calibration_f old;

	assert(mutex_depth == 1);
	lock_write(&publication);
	old = *p;
	*p = next;
	unlock_write(&publication);
	return old;
}

static micam_cpu_cycles_calibration_f read_hook(micam_cpu_cycles_calibration_f *p)
{
	micam_cpu_cycles_calibration_f current;

	lock_read(&publication);
	current = *p;
	unlock_read(&publication);
	return current;
}

#define __rcu
#define rcu_replace_pointer(p, value, cond) replace_hook(&(p), value)
#define rcu_dereference(p) read_hook(&(p))
#define rcu_read_lock() lock_read(&readers)
#define rcu_read_unlock() unlock_read(&readers)
static void synchronize_rcu(void)
{
	if (watch_grace)
		event_set(&draining);
	lock_write(&readers);
	unlock_write(&readers);
}

/* WALT CALLBACK */

static u64 calibrate(u64 wc, int cpu, u64 delta)
{
	assert(wc == 0x1122334455667788ULL && cpu == 7 && delta == 0x100000025ULL);
	return delta + 128;
}

static u64 wait_in_callback(u64 wc, int cpu, u64 delta)
{
	event_set(&entered);
	event_wait(&release_reader);
	return calibrate(wc, cpu, delta);
}

static u64 run_hook(void)
{
	return micam_calibrate_cycles(0x1122334455667788ULL, 7, 0x100000025ULL);
}

static void read_one(void *unused)
{
	assert(run_hook() == 0x1000000a5ULL);
}

static void detach(void *unused)
{
	unregister_micam_cpu_cycles_calibration_hook();
	event_set(&detached);
}

int main(void)
{
	test_thread reader, remover;

	assert(run_hook() == 0x100000025ULL);
	register_micam_cpu_cycles_calibration_hook(calibrate);
	register_micam_cpu_cycles_calibration_hook(NULL);
	assert(run_hook() == 0x1000000a5ULL);
	event_init(&entered);
	event_init(&release_reader);
	event_init(&draining);
	event_init(&detached);
	register_micam_cpu_cycles_calibration_hook(wait_in_callback);
	watch_grace = 1;
	thread_create(&reader, read_one, NULL);
	event_wait(&entered);
	thread_create(&remover, detach, NULL);
	event_wait(&draining);
	assert(!read_hook(&micam_cycle_hook));
	assert(!event_ready(&detached));
	event_set(&release_reader);
	thread_join(reader);
	thread_join(remover);
	assert(event_ready(&detached));
	assert(run_hook() == 0x100000025ULL);
	unregister_micam_cpu_cycles_calibration_hook();
	event_destroy(&entered);
	event_destroy(&release_reader);
	event_destroy(&draining);
	event_destroy(&detached);
	return 0;
}
