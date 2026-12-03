/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint64_t u64;
typedef u64 atomic64_t;
typedef int atomic_t;
#ifdef _WIN32
typedef int pid_t;
#endif
struct task_struct { int pid, tgid; };
struct kobject { int dummy; };
struct kobj_attribute { int dummy; };
struct ctl_table_header { int dummy; };

#define NSEC_PER_SEC 1000000000ULL
#define NSEC_PER_USEC 1000
#define TASK_IDLE 23
#define ATOMIC64_INIT(v) (v)
#define ATOMIC_INIT(v) (v)
#define atomic64_read(p) (*(p))
#define atomic64_set(p, v) (*(p) = (v))
#define atomic_read(p) (*(p))
#define atomic_set(p, v) (*(p) = (v))
#define atomic_cmpxchg(p, old, v) do { if (*(p) == (old)) *(p) = (v); } while (0)
#define div_u64(x, y) ((x) / (y))
#define div64_u64(x, y) ((x) / (y))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define clamp_t(t, v, lo, hi) (min(max_t(t, v, lo), (t)(hi)))
#define READ_ONCE(v) (v)
#define WRITE_ONCE(v, x) ((v) = (x))
#define DEFINE_RAW_SPINLOCK(l) int l = 0
#define raw_spin_lock_irqsave(l, f) do { assert(!*(l)); *(l) = 1; (f) = 1; } while (0)
#define raw_spin_unlock_irqrestore(l, f) do { assert(*(l) && (f)); *(l) = 0; } while (0)
#define sysfs_emit(b, ...) snprintf(b, PAGE_SIZE, __VA_ARGS__)

static u64 now, slept;
static struct task_struct task = { 41, 40 };
#define current (&task)
static u64 sched_clock(void) { return now; }
static void usleep_range_state(unsigned long lo, unsigned long hi, int state);

static int kstrtoint(const char *s, unsigned int base, int *v)
{
	char *end;
	long long value;
	errno = 0;
	value = strtoll(s, &end, base);
	if (s == end || (*end && *end != '\n'))
		return -EINVAL;
	if (errno || value < INT_MIN || value > INT_MAX)
		return -ERANGE;
	*v = (int)value;
	return 0;
}
static int kstrtouint(const char *s, unsigned int base, unsigned int *v)
{
	int value, ret = kstrtoint(s, base, &value);
	if (ret || value < 0)
		return -EINVAL;
	*v = value;
	return 0;
}

static int resources, fail_at, step, kernel_kobj, penalty_group, penalty_table;
static struct ctl_table_header sysctl;
static struct kobject root;

static bool alloc_step(void) { return ++step != fail_at; }
static struct kobject *kobject_create_and_add(const char *name, int parent)
{
	assert(!resources && !strcmp(name, "sched_penalty"));
	if (!alloc_step()) return NULL;
	resources++;
	return &root;
}
static int sysfs_create_group(struct kobject *k, const int *g)
{
	assert(resources == 1 && k == &root && g == &penalty_group);
	if (!alloc_step()) return -ENOMEM;
	resources++;
	return 0;
}
static struct ctl_table_header *register_sysctl(const char *name, int table)
{
	assert(resources == 2 && !strcmp(name, "walt"));
	if (!alloc_step()) return NULL;
	resources++;
	return &sysctl;
}
static int register_trace_android_vh_exit_check(void (*f)(void *, struct task_struct *), void *p)
{
	assert(resources == 3 && f && !p);
	if (!alloc_step()) return -EBUSY;
	resources++;
	return 0;
}
static int register_trace_android_rvh_before_do_sched_yield(void (*f)(void *, long *), void *p)
{
	assert(resources == 4 && f && !p);
	if (!alloc_step()) return ENOMEM; /* R54 rvh_func_add() uses positive ENOMEM */
	resources++;
	return 0;
}
static void unregister_trace_android_vh_exit_check(void (*f)(void *, struct task_struct *), void *p)
{
	assert(resources == 4);
	resources--;
}
static bool drained;
static void tracepoint_synchronize_unregister(void)
{
	assert(resources == 3);
	drained = true;
}
static void unregister_sysctl_table(struct ctl_table_header *h)
{
	assert(resources == 3 && h == &sysctl);
	resources--;
}
static void sysfs_remove_group(struct kobject *k, const int *g)
{
	assert(resources == 2 && k == &root && g == &penalty_group);
	resources--;
}
static void kobject_put(struct kobject *k) { assert(resources == 1 && k == &root); resources--; }

/* PRODUCTION */

static void usleep_range_state(unsigned long lo, unsigned long hi, int state)
{
	assert(!penalty_lock && lo && hi == lo && state == TASK_IDLE);
	slept += lo;
	now += lo * NSEC_PER_USEC;
}

static void test_pacing(void)
{
	struct task_struct leader = { 40, 40 };
	long skip = 0;
	char buf[PAGE_SIZE];

	now = NSEC_PER_SEC;
	penalty_before_yield(NULL, &skip);
	assert(!skip && !slept);
	assert(fps_store(NULL, NULL, "60", 2) == 2);
	penalty_before_yield(NULL, &skip);
	assert(!skip);
	assert(fps_store(NULL, NULL, "241", 3) == -EINVAL);
	assert(fps_store(NULL, NULL, "-1", 2) == -EINVAL);
	assert(fps_show(NULL, NULL, buf) == 3 && !strcmp(buf, "60\n"));
	sched_auto_penalty = 2;
	assert(target_pid_store(NULL, NULL, "44", 2) == 2);
	penalty_before_yield(NULL, &skip);
	assert(!skip);
	assert(target_pid_store(NULL, NULL, "40", 2) == 2);
	assert(target_pid_store(NULL, NULL, "-3", 2) == -EINVAL);
	penalty_before_yield(NULL, &skip);
	assert(skip && !slept);
	now += 4 * NSEC_PER_USEC * 1000;
	penalty_before_yield(NULL, &skip);
	assert(slept == 2000);
	penalty_before_yield(NULL, &skip);
	assert(slept == 3000);
	assert(penalty_headroom_store(NULL, NULL, "4000000", 7) == 7);
	assert(penalty_headroom_store(NULL, NULL, "-1", 2) == -EINVAL);
	penalty_before_yield(NULL, &skip);
	assert(slept == 7000);
	penalty_before_yield(NULL, &skip);
	assert(slept == 11000);
	penalty_before_yield(NULL, &skip);
	assert(slept == 12566); /* frame minus 100 us margin */
	penalty_before_yield(NULL, &skip);
	assert(slept == 12566);
	now = 10; /* migrated to a clock behind the previous sample */
	penalty_before_yield(NULL, &skip);
	assert(slept == 12566);
	penalty_task_exit(NULL, &task);
	assert(atomic_read(&game_pid) == leader.pid);
	penalty_task_exit(NULL, &leader);
	assert(!atomic_read(&game_pid) && !slots[0].count && !slots[1].count);
	assert(fps_store(NULL, NULL, "0", 1) == 1);
	skip = 0;
	penalty_before_yield(NULL, &skip);
	assert(!skip);
}

static void test_slots(void)
{
	struct penalty_status *first, *second;
	first = penalty_slot(6, 1);
	first->count = 123;
	first->last = 1;
	second = penalty_slot(7, 1);
	second->count = 5;
	assert(first != second && penalty_slot(8, 2) == second);
	second->count = 2;
	assert(penalty_slot(9, INACTIVE_NS + 2) == first);
}

int main(void)
{
	int i;
	test_pacing();
	test_slots();
	for (i = 1; i <= 5; i++) {
		step = 0;
		fail_at = i;
		drained = false;
		assert(penalty_init() == (i == 4 ? -EBUSY : -ENOMEM));
		assert(!resources && step == i && drained == (i == 5));
	}
	step = fail_at = 0;
	assert(!penalty_init() && resources == 5);
	puts("sched_penalty pacing, clock rollback, controls, pid exit, eviction and init rollback passed");
	return 0;
}
