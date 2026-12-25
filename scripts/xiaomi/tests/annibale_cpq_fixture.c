// SPDX-License-Identifier: GPL-2.0-only
/* Single-threaded CPQ fixture. Emulates the block layer, no I/O or real time. */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint16_t u16;
typedef uint32_t u32;
typedef unsigned long long u64, sector_t;
typedef unsigned int blk_insert_t, blk_opf_t;
typedef int atomic_t, spinlock_t;
#define atomic_set(p, v) (*(p) = (v))
#define atomic_read(p) (*(p))
#define atomic_inc(p) (++*(p))
#define atomic_dec(p) (--*(p))
#define HZ 250
#define NSEC_PER_MSEC 1000000ULL
#define msecs_to_jiffies(t) (((unsigned int)(t) + 3U) / 4U)
#define jiffies_to_msecs(t) ((t) * 4U)
#define time_after(x, y) ((long)((y) - (x)) < 0)
#define time_before(x, y) time_after(y, x)
#define time_is_before_eq_jiffies(t) (!time_after(t, jiffies))
#define div_u64(a, b) ((a) / (b))
#define DIV_ROUND_UP_ULL(a, b) (((a) + (b) - 1) / (b))
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#define min(a, b) ((a) < (b) ? (a) : (b))
#define max(a, b) ((a) > (b) ? (a) : (b))
#define WARN_ON_ONCE(x) warn_if(!!(x))
#define WARN_ONCE(x, ...) do { if (x) { fprintf(stderr, __VA_ARGS__); abort(); } } while (0)
#define pr_debug_ratelimited(...) ((void)0)
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x, y) ((x) = (y))
#define spin_lock_init(l) (*(l) = 0)
#define spin_lock_irq(l) do { assert(!*(l)); *(l) = 1; } while (0)
#define spin_unlock_irq(l) do { assert(*(l)); *(l) = 0; } while (0)
#define lockdep_assert_held(l) assert(*(l) == 1)
#define spin_lock_irqsave(l, f) do { (f) = 1; spin_lock_irq(l); } while (0)
#define spin_unlock_irqrestore(l, f) do { assert(f); spin_unlock_irq(l); } while (0)
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#define sysfs_emit(buf, ...) snprintf(buf, 64, __VA_ARGS__)
static unsigned long jiffies = 123;
static int warnings;
static bool warn_if(bool value) { warnings += value; return value; }

static int kstrtoint(const char *s, int base, int *v)
{
	char *end;
	long n = strtol(s, &end, base);

	if (end == s || *end || n > INT_MAX || n < INT_MIN)
		return -EINVAL;
	*v = (int)n;
	return 0;
}

struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD(name) struct list_head name = { &name, &name }
#define INIT_LIST_HEAD(p) ((p)->next = (p)->prev = (p))
#define list_empty(p) ((p)->next == (p))
#define list_empty_careful(p) list_empty(p)
#define list_first_entry(p, t, m) container_of((p)->next, t, m)
#define list_add_tail(p, head) list_add(p, (head)->prev)
#define rq_entry_fifo(p) container_of(p, struct request, queuelist)
static void list_add(struct list_head *p, struct list_head *head)
{
	assert(list_empty(p));
	p->prev = head;
	p->next = head->next;
	head->next->prev = p;
	head->next = p;
}
static void list_del_init(struct list_head *p)
{
	p->prev->next = p->next;
	p->next->prev = p->prev;
	INIT_LIST_HEAD(p);
}
static void list_move(struct list_head *p, struct list_head *head)
{
	list_del_init(p);
	list_add(p, head);
}

struct cgroup { const char *kn; struct cgroup *parent; };
static struct cgroup root = { "/", NULL }, leaf = { "background", &root }, *task = &root;
static int readers;
#define rcu_read_lock() (++readers)
#define rcu_read_unlock() (--readers)
#define task_cgroup(t, i) task
#define cgroup_parent(cg) ((cg)->parent)
static int kernfs_path_from_node(const char *name, const char *parent, char *path, size_t size)
{
	assert(readers == 1 && parent == root.kn);
	if (!name)
		return -EINVAL;
	snprintf(path, size, "/%s", name);
	return (int)strlen(path);
}

enum hrtimer_restart { HRTIMER_NORESTART };
struct hrtimer {
	enum hrtimer_restart (*function)(struct hrtimer *);
	bool active, running;
	u64 ns;
};
static int cancels;
#define hrtimer_init(t, clock, mode) ((t)->active = false)
#define hrtimer_callback_running(t) ((t)->running)
#define ns_to_ktime(t) (t)
#define hrtimer_start(t, delay, mode) do { assert(!(t)->active); (t)->active = true; (t)->ns = (delay); } while (0)
#define hrtimer_try_to_cancel(t) ((t)->active = false)
#define hrtimer_cancel(t) do { assert(!(t)->running); (t)->active = false; ++cancels; } while (0)

enum { READ, WRITE, SYNC };
enum { IOPRIO_CLASS_NONE, IOPRIO_CLASS_RT, IOPRIO_CLASS_BE, IOPRIO_CLASS_IDLE };
enum elv_merge { ELEVATOR_NO_MERGE, ELEVATOR_FRONT_MERGE, ELEVATOR_DISCARD_MERGE };
#define IOPRIO_PRIO_CLASS(p) ((p) >> 13)
#define RQF_STARTED 1
#define BLK_MQ_INSERT_AT_HEAD 1
struct elevator_type { int unused; };
struct elevator_queue { void *elevator_data; int kobj; };
struct request_queue {
	struct elevator_queue *elevator;
	struct request *last_merge;
	unsigned int nr_requests;
	bool zoned, shared;
};
struct sbitmap_queue { struct { int shift; } sb; int shallow; };
struct blk_mq_tags { struct sbitmap_queue bitmap_tags; };
struct blk_mq_hw_ctx { struct request_queue *queue; struct blk_mq_tags *sched_tags; };
struct blk_mq_alloc_data { struct request_queue *q; struct blk_mq_hw_ctx *hctx; int shallow_depth; };
struct rb_node { struct rb_node *rb_left, *rb_right; bool present; };
struct rb_root { struct rb_node *rb_node; };
struct request {
	struct request_queue *q;
	struct { void *priv[2]; } elv;
	struct list_head queuelist;
	struct rb_node rb_node;
	sector_t pos;
	unsigned int bytes, dir, rq_flags;
	u16 ioprio;
	unsigned long fifo_time;
};
struct bio { u16 bi_ioprio; unsigned int dir; sector_t end; };
#define RB_ROOT ((struct rb_root){ NULL })
#define RB_EMPTY_ROOT(root) (!(root)->rb_node)
#define RB_EMPTY_NODE(node) (!(node)->present)
#define rb_entry_rq(p) container_of(p, struct request, rb_node)
#define req_get_ioprio(rq) ((rq)->ioprio)
#define rq_data_dir(rq) ((rq)->dir)
#define bio_data_dir(bio) ((bio)->dir)
#define bio_end_sector(bio) ((bio)->end)
#define blk_rq_pos(rq) ((rq)->pos)
#define blk_rq_bytes(rq) ((rq)->bytes)
#define op_is_sync(opf) ((opf) & SYNC)
#define op_is_write(opf) ((opf) & WRITE)
#define sbitmap_queue_min_shallow_depth(bt, n) ((bt)->shallow = (n))
#define blk_queue_is_zoned(q) ((q)->zoned)
#define blk_queue_flag_set(flag, q) ((q)->shared = true)
#define rq_mergeable(rq) true
#define elv_rqhash_add(q, rq) ((void)0)
#define elv_rqhash_del(q, rq) ((void)0)
#define blk_discard_mergable(rq) false
#define elv_bio_merge_ok(rq, bio) true
#define trace_block_rq_insert(rq) ((void)0)
#define blk_mq_sched_try_insert_merge(q, rq, freed) false
#define blk_mq_sched_try_merge(q, bio, segs, freed) false
#define blk_mq_free_request(rq) abort()
#define blk_mq_free_requests(freed) assert(list_empty(freed))

/* A sorted right spine exercises production tree lookup without Linux rbtree. */
static void elv_rb_add(struct rb_root *root, struct request *rq)
{
	struct rb_node **it = &root->rb_node;
	while (*it && rb_entry_rq(*it)->pos < rq->pos)
		it = &(*it)->rb_right;
	assert(!rq->rb_node.present);
	rq->rb_node.present = true;
	rq->rb_node.rb_right = *it;
	*it = &rq->rb_node;
}
static void elv_rb_del(struct rb_root *root, struct request *rq)
{
	struct rb_node **it = &root->rb_node;
	while (*it && *it != &rq->rb_node)
		it = &(*it)->rb_right;
	assert(*it && rq->rb_node.present);
	*it = rq->rb_node.rb_right;
	rq->rb_node.present = false;
}
static struct request *elv_rb_find(struct rb_root *root, sector_t sector)
{
	for (struct rb_node *n = root->rb_node; n; n = n->rb_right)
		if (rb_entry_rq(n)->pos == sector)
			return rb_entry_rq(n);
	return NULL;
}

static struct elevator_queue elevator;
static struct request_queue q;
static struct blk_mq_tags tags;
static struct blk_mq_hw_ctx hctx = { &q, &tags };
static int fail_alloc, puts_count, kicks;
#define elevator_alloc(q, e) (fail_alloc == 1 ? NULL : &elevator)
#define kzalloc_node(n, flags, node) (fail_alloc == 2 ? NULL : calloc(1, (n)))
#define kobject_put(obj) do { assert((obj) == &elevator.kobj); puts_count++; } while (0)
#define kfree(ptr) free(ptr)
static void blk_mq_run_hw_queues(struct request_queue *queue, bool async);

/* PRODUCTION */

static struct cpq_data *cpqd;
static void blk_mq_run_hw_queues(struct request_queue *queue, bool async)
{
	assert(async && queue == &q && !cpqd->lock);
	++kicks;
}

static void start(void)
{
	task = &root;
	q.nr_requests = 256;
	tags.bitmap_tags.sb.shift = 6;
	assert(cpq_init_sched(&q, NULL) == 0 && q.elevator == &elevator && q.shared);
	assert(cpq_init_hctx(&hctx, 0) == 0);
	cpqd = elevator.elevator_data;
	assert(!cpq_has_work(&hctx));
}
static void stop(void)
{
	int old = cancels;

	assert(!cpq_has_work(&hctx) && !cpqd->outstanding && !readers);
	cpq_exit_sched(&elevator);
	assert(cancels == old + 1 && !warnings);
	q.elevator = NULL;
}
static void insert(struct request *rq, bool bg, bool head)
{
	LIST_HEAD(list);

	task = bg ? &leaf : &root;
	list_add_tail(&rq->queuelist, &list);
	cpq_insert_requests(&hctx, &list, head ? BLK_MQ_INSERT_AT_HEAD : 0);
	assert(list_empty(&list) && cpq_has_work(&hctx));
}
static void queue_io(struct request *rq, int cls, bool bg, sector_t pos, unsigned int dir)
{
	memset(rq, 0, sizeof(*rq));
	rq->q = &q;
	rq->ioprio = (u16)(cls << 13);
	rq->pos = pos;
	rq->bytes = 4096;
	rq->dir = dir;
	INIT_LIST_HEAD(&rq->queuelist);
	cpq_prepare_request(rq);
	insert(rq, bg, false);
}
static void complete(struct request *rq)
{
	assert(cpq_dispatch_request(&hctx) == rq && (rq->rq_flags & RQF_STARTED));
	cpq_finish_request(rq);
	assert(!rq->elv.priv[0] && !rq->elv.priv[1]);
}

static void test_init_and_depth(void)
{
	struct blk_mq_alloc_data data = { &q, &hctx, 0 };
	char buf[64];

	q.zoned = true;
	assert(cpq_init_sched(&q, NULL) == -EOPNOTSUPP && !q.elevator);
	q.zoned = false;
	for (fail_alloc = 1; fail_alloc <= 2; fail_alloc++)
		assert(cpq_init_sched(&q, NULL) == -ENOMEM && !q.elevator);
	assert(puts_count == 1 && !q.shared);
	fail_alloc = 0;
	start();
	assert(cpqd->async_depth == 256 && tags.bitmap_tags.shallow == 1);
	assert(cpq_async_depth_store(&elevator, "5", 1) == 1);
	cpq_limit_depth(SYNC | READ, &data);
	assert(!data.shallow_depth);
	cpq_limit_depth(SYNC | WRITE, &data);
	assert(data.shallow_depth == 2);
	assert(cpq_async_depth_store(&elevator, "-1", 2) == 2);
	cpq_limit_depth(WRITE, &data);
	assert(data.shallow_depth == 1 && cpq_to_word_depth(&hctx, INT_MAX) == 64);
	cpq_depth_updated(&hctx);
	assert(cpqd->async_depth == 256);
	assert(cpq_read_expire_store(&elevator, "bad", 3) == -EINVAL);
	assert(cpq_read_expire_show(&elevator, buf) == 4 && !strcmp(buf, "500\n"));
	assert(cpq_write_expire_show(&elevator, buf) == 5 && !strcmp(buf, "5000\n"));
	assert(cpqd->io_threshold == 8 && cpqd->prio_aging_expire == 2500);
	assert(cpqd->per_group[FORE_GROUND].time_out == 4000 &&
	       cpqd->per_group[BACK_GROUND].time_out == 1000);
	stop();
}

static void test_owner(void)
{
	struct request a = { .q = &q };
	struct cpq_per_prio *owner;

	start();
	cpq_prepare_request(&a);
	cpq_finish_request(&a);
	assert(cpq_current_group() == FORE_GROUND);
	task = &leaf;
	leaf.kn = "background-extended";
	assert(cpq_current_group() == FORE_GROUND);
	leaf.kn = NULL;
	assert(cpq_current_group() == FORE_GROUND);
	leaf.kn = "background";
	assert(cpq_current_group() == BACK_GROUND);
	queue_io(&a, 7, true, 99, READ);
	owner = &cpqd->per_group[BACK_GROUND].per_prio[CPQ_BE_PRIO];
	assert(a.elv.priv[0] == owner && cpqd->outstanding == 1);
	assert(cpq_dispatch_request(&hctx) == &a);
	assert(owner->stats.dispatched == 1 && !cpq_has_work(&hctx));
	insert(&a, false, true);
	assert(a.elv.priv[0] == owner && owner->stats.inserted == 1 && cpqd->outstanding == 1);
	complete(&a);
	assert(owner->stats.completed == 1 && owner->stats.dispatched == 2);
	stop();
}

static void test_merge(void)
{
	struct request a, b, *found = NULL;
	struct bio bio = { 0, READ, 30 };
	unsigned long expiry;

	start();
	queue_io(&b, 0, true, 30, READ);
	jiffies++;
	queue_io(&a, 0, false, 20, READ);
	expiry = a.fifo_time;
	spin_lock_irq(&cpqd->lock);
	assert(cpq_request_merge(&q, &found, &bio) == ELEVATOR_FRONT_MERGE && found == &b);
	cpq_merged_requests(&q, &a, &b);
	spin_unlock_irq(&cpqd->lock);
	cpq_finish_request(&b);
	assert(a.fifo_time == expiry && cpq_group_no_more_request(&cpqd->per_group[BACK_GROUND]));
	complete(&a);
	queue_io(&b, 0, false, 30, READ);
	expiry = b.fifo_time;
	jiffies++;
	queue_io(&a, 0, false, 20, READ);
	spin_lock_irq(&cpqd->lock);
	cpq_merged_requests(&q, &a, &b);
	spin_unlock_irq(&cpqd->lock);
	cpq_finish_request(&b);
	assert(a.fifo_time == expiry);
	complete(&a);
	stop();
}

static void test_dispatch(void)
{
	struct request a, b, c;
	struct cpq_per_group *fg;

	start();
	fg = &cpqd->per_group[FORE_GROUND];
	queue_io(&a, IOPRIO_CLASS_BE, false, 10, READ);
	queue_io(&b, IOPRIO_CLASS_RT, false, 20, WRITE);
	b.bytes = UINT_MAX;
	complete(&b);
	assert(fg->time_cost == 168);
	assert(cpq_read_expire_store(&elevator, "0", 1) == 1);
	complete(&a);
	assert(fg->time_cost == 168 + 89);
	queue_io(&a, IOPRIO_CLASS_IDLE, false, 10, WRITE);
	jiffies += cpqd->prio_aging_expire;
	queue_io(&b, IOPRIO_CLASS_RT, false, 20, READ);
	complete(&a);
	complete(&b);
	fg->time_out = 1;
	fg->time_cost = 0;
	queue_io(&a, 0, false, 30, READ);
	queue_io(&b, 0, false, 40, READ);
	queue_io(&c, 0, true, 50, READ);
	complete(&a);
	complete(&c);
	assert(!fg->time_cost && fg->last_expire_reason == GROUP_TIMEOUT);
	complete(&b);
	stop();
}

static void test_idle(void)
{
	struct request a, b, c;
	struct hrtimer *timer;
	char buf[64];

	start();
	timer = &cpqd->idle_slice_timer;
	assert(cpq_io_threshold_store(&elevator, "1", 1) == 1);
	queue_io(&a, 0, false, 10, READ);
	queue_io(&b, 0, true, 30, WRITE);
	complete(&a);
	assert(!cpq_dispatch_request(&hctx) && timer->active && cpqd->wait_request);
	assert(timer->ns == 1000000 && !kicks);
	queue_io(&c, 0, false, 20, READ);
	complete(&c);
	assert(!timer->active && !cpqd->wait_request && !kicks);
	assert(!cpq_dispatch_request(&hctx) && timer->active);
	timer->active = false;
	timer->running = true;
	assert(timer->function(timer) == HRTIMER_NORESTART && kicks == 1 && !cpqd->wait_request);
	timer->running = false;
	complete(&b);
	queue_io(&a, 0, false, 10, READ);
	queue_io(&b, 0, true, 30, WRITE);
	complete(&a);
	assert(!cpq_dispatch_request(&hctx) && timer->active);
	assert(cpq_slice_idle_store(&elevator, "0", 1) == 1);
	assert(cpq_slice_idle_show(&elevator, buf) == 2 && !strcmp(buf, "0\n"));
	assert(!cpqd->wait_request && !timer->active && kicks == 2);
	complete(&b);
	stop();
}

int main(void)
{
	test_init_and_depth();
	test_owner();
	test_merge();
	test_dispatch();
	test_idle();
	puts("CPQ host: init/depth, requeue, merge, aging, budgets and idle wakeup passed");
	return 0;
}
