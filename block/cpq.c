// SPDX-License-Identifier: GPL-2.0
/*
 * Command Priority Queueing I/O scheduler.
 * Ported from MiCode/Xiaomi_Kernel_OpenSource, byron-w-oss
 * 3d7aea9f6afa76666a57c879de9d646059edb71f, drivers/xiaomi/cpq/cpq.c.
 * FIFO deadlines and idle threshold follow block/cpq/cpq.c from bixi-v-oss
 * 56295df675b92553f83bbf333f88b0c6ee8fa7bc in the same repository.
 * Like mq-deadline (Copyright (C) 2016 Jens Axboe), share a scheduler
 * across hardware queues. This variant is for conventional block devices.
 */
#include <linux/kernel.h>
#include <linux/fs.h>
#include <linux/blkdev.h>
#include <linux/bio.h>
#include <linux/module.h>
#include <linux/slab.h>
#include <linux/init.h>
#include <linux/compiler.h>
#include <linux/rbtree.h>
#include <linux/sbitmap.h>
#include <linux/cgroup.h>

#include <trace/events/block.h>

#include "elevator.h"
#include "blk.h"
#include "blk-mq.h"
#include "blk-mq-debugfs.h"
#include "blk-mq-sched.h"

static const int read_expire = HZ / 2;  /* max time before a read is submitted. */
static const int write_expire = 5 * HZ; /* ditto for writes, these limits are SOFT! */
/*
 * Time after which to dispatch lower priority requests even if higher
 * priority requests are pending.
 */
static const int prio_aging_expire = 10 * HZ;
static const int writes_starved = 2;    /* max times reads can starve a write */
static const int fifo_batch = 16;       /* limit on sequential I/O per batch */

/* Upstream UFS service estimates in microseconds, indexed by 4..512 KiB. */
static const unsigned int ufs_timecost_table[2][8] = {
	{ 89, 107, 118, 124, 151, 167, 197, 291 },
	{ 50,  54,  56,  61,  65,  86, 136, 168 }
};

enum cpq_data_dir {
	CPQ_READ		= READ,
	CPQ_WRITE	= WRITE,
};

enum { CPQ_DIR_COUNT = 2 };

enum cpq_prio {
	CPQ_RT_PRIO	= 0,
	CPQ_BE_PRIO	= 1,
	CPQ_IDLE_PRIO	= 2,
	CPQ_PRIO_MAX	= 2,
};

enum { CPQ_PRIO_COUNT = 3 };

enum cpq_group {
	FORE_GROUND = 0,
	BACK_GROUND = 1,
	GROUND_NUM = 2,
};
enum cpq_group_expiration {
	GROUP_NO_MORE_REQUEST,
	GROUP_TIMEOUT,
	GROUP_PREEMPTED,
};

/*
 * I/O statistics per I/O priority. It is fine if these counters overflow.
 * What matters is that these counters are at least as wide as
 * log2(max_outstanding_requests).
 */
struct io_stats_per_prio {
	uint32_t inserted;
	uint32_t merged;
	uint32_t dispatched;
	atomic_t completed;
};

/*
 * CPQ scheduler data per I/O priority (enum cpq_prio). Requests are
 * present on both sort_list[] and fifo_list[].
 */
struct cpq_per_prio {
	struct list_head dispatch;
	struct rb_root sort_list[CPQ_DIR_COUNT];
	struct list_head fifo_list[CPQ_DIR_COUNT];
	/* Position of the most recently dispatched request. */
	sector_t latest_pos[CPQ_DIR_COUNT];
	struct io_stats_per_prio stats;
};

struct cpq_per_group {
	struct cpq_per_prio per_prio[CPQ_PRIO_COUNT];
	unsigned long time_cost;
	unsigned int time_out;
	enum cpq_group_expiration last_expire_reason;
};

struct cpq_data {
	/*
	 * run time data
	 */

	struct cpq_per_group per_group[GROUND_NUM];
	enum cpq_group in_service_group;

	/* Data direction of latest dispatched request. */
	enum cpq_data_dir last_dir;
	unsigned int batching;		/* number of sequential requests made */
	unsigned int starved;		/* times reads have starved writes */

	/*
	 * settings that change how the i/o scheduler behaves
	 */
	unsigned int fifo_expire[CPQ_DIR_COUNT];
	unsigned int fifo_batch;
	unsigned int writes_starved;
	int front_merges;
	u32 async_depth;
	unsigned int prio_aging_expire;

	struct hrtimer idle_slice_timer;
	u64 cpq_slice_idle;
	int cpq_log;
	bool wait_request;
	bool timer_flag;
	atomic_t outstanding;
	struct request_queue *queue;
	int io_threshold;

	spinlock_t lock;
};

/* Maps an I/O priority class to a CPQ scheduler priority. */
static const enum cpq_prio ioprio_class_to_prio[] = {
	[IOPRIO_CLASS_NONE]	= CPQ_BE_PRIO,
	[IOPRIO_CLASS_RT]	= CPQ_RT_PRIO,
	[IOPRIO_CLASS_BE]	= CPQ_BE_PRIO,
	[IOPRIO_CLASS_IDLE]	= CPQ_IDLE_PRIO,
};

static inline struct rb_root *
cpq_rb_root(struct cpq_per_prio *per_prio, struct request *rq)
{
	return &per_prio->sort_list[rq_data_dir(rq)];
}

static enum cpq_prio cpq_priority(u16 ioprio)
{
	unsigned int cls = IOPRIO_PRIO_CLASS(ioprio);

	if (cls >= ARRAY_SIZE(ioprio_class_to_prio))
		return CPQ_BE_PRIO;
	return ioprio_class_to_prio[cls];
}

/*
 * kernfs owns the name. Copy the path relative to the parent under the
 * rename lock, with a spare byte so a longer name cannot match a prefix.
 */
static enum cpq_group cpq_current_group(void)
{
	struct cgroup *cgrp, *parent;
	char path[sizeof("/background") + 1];
	int len = 0;

	rcu_read_lock();
	cgrp = task_cgroup(current, cpuset_cgrp_id);
	parent = cgroup_parent(cgrp);
	if (parent)
		len = kernfs_path_from_node(cgrp->kn, parent->kn, path, sizeof(path));
	rcu_read_unlock();

	if (len == (int)sizeof("/background") - 1 && !strcmp(path, "/background"))
		return BACK_GROUND;
	return FORE_GROUND;
}

/*
 * The block layer can reinsert the same request on a different task.
 * Keep its first owner and charge it once until finish_request.
 */
static struct cpq_per_prio *cpq_account_request(struct cpq_data *cpqd,
					       struct request *rq)
{
	struct cpq_per_prio *owner = rq->elv.priv[0];
	struct cpq_per_group *group;

	lockdep_assert_held(&cpqd->lock);
	if (owner)
		return owner;
	group = &cpqd->per_group[cpq_current_group()];
	owner = &group->per_prio[cpq_priority(req_get_ioprio(rq))];
	owner->stats.inserted++;
	atomic_inc(&cpqd->outstanding);
	rq->elv.priv[0] = owner;
	rq->elv.priv[1] = group;
	return owner;
}

/*
 * Return the first request for which blk_rq_pos() >= @pos.
 */
static inline struct request *cpq_from_pos(struct cpq_per_prio *per_prio,
				enum cpq_data_dir data_dir, sector_t pos)
{
	struct rb_node *node = per_prio->sort_list[data_dir].rb_node;
	struct request *rq, *res = NULL;

	if (!node)
		return NULL;

	while (node) {
		rq = rb_entry_rq(node);
		if (blk_rq_pos(rq) >= pos) {
			res = rq;
			node = node->rb_left;
		} else {
			node = node->rb_right;
		}
	}
	return res;
}

static void
cpq_add_rq_rb(struct cpq_per_prio *per_prio, struct request *rq)
{
	struct rb_root *root = cpq_rb_root(per_prio, rq);

	elv_rb_add(root, rq);
}

static inline void
cpq_del_rq_rb(struct cpq_per_prio *per_prio, struct request *rq)
{
	elv_rb_del(cpq_rb_root(per_prio, rq), rq);
}

/*
 * remove rq from rbtree and fifo.
 */
static void cpq_remove_request(struct request_queue *q,
				    struct cpq_per_prio *per_prio,
				    struct request *rq)
{
	list_del_init(&rq->queuelist);

	/*
	 * We might not be on the rbtree, if we are doing an insert merge
	 */
	if (!RB_EMPTY_NODE(&rq->rb_node))
		cpq_del_rq_rb(per_prio, rq);

	elv_rqhash_del(q, rq);
	if (q->last_merge == rq)
		q->last_merge = NULL;
}

static void cpq_request_merged(struct request_queue *q, struct request *req,
			      enum elv_merge type)
{
	struct cpq_data *cpqd = q->elevator->elevator_data;
	struct cpq_per_prio *per_prio = req->elv.priv[0];

	lockdep_assert_held(&cpqd->lock);

	/*
	 * if the merge was a front merge, we need to reposition request
	 */
	if (type == ELEVATOR_FRONT_MERGE) {
		elv_rb_del(cpq_rb_root(per_prio, req), req);
		cpq_add_rq_rb(per_prio, req);
	}
}

/*
 * Callback function that is invoked after @next has been merged into @req.
 */
static void cpq_merged_requests(struct request_queue *q, struct request *req,
			       struct request *next)
{
	struct cpq_data *cpqd = q->elevator->elevator_data;
	struct cpq_per_prio *per_prio = next->elv.priv[0];

	lockdep_assert_held(&cpqd->lock);
	per_prio->stats.merged++;

	/*
	 * if next expires before rq, assign its expire time to rq
	 * and move into next position (next will be deleted) in fifo
	 */
	if (req->elv.priv[0] == per_prio && !list_empty(&req->queuelist) &&
	    !list_empty(&next->queuelist)) {
		if (time_before((unsigned long)next->fifo_time,
				(unsigned long)req->fifo_time)) {
			list_move(&req->queuelist, &next->queuelist);
			req->fifo_time = next->fifo_time;
		}
	}

	/*
	 * kill knowledge of next, this one is a goner
	 */
	cpq_remove_request(q, per_prio, next);
}

/*
 * move an entry to dispatch queue
 */
static void
cpq_move_request(struct cpq_data *cpqd, struct cpq_per_prio *per_prio,
		      struct request *rq)
{
	/*
	 * take it off the sort and fifo list
	 */
	cpq_remove_request(rq->q, per_prio, rq);
}

/* Number of requests queued for a given priority level. */
static u32 cpq_queued(struct cpq_data *cpqd, struct cpq_per_group *cpq_group, enum cpq_prio prio)
{
	const struct io_stats_per_prio *stats = &cpq_group->per_prio[prio].stats;

	lockdep_assert_held(&cpqd->lock);

	return stats->inserted - atomic_read(&stats->completed);
}

/*
 * cpq_check_fifo returns true if and only if there are expired requests
 * in the FIFO list. Requires !list_empty(&per_prio->fifo_list[data_dir]).
 */
static inline bool cpq_check_fifo(struct cpq_per_prio *per_prio,
				      enum cpq_data_dir data_dir)
{
	struct request *rq = rq_entry_fifo(per_prio->fifo_list[data_dir].next);

	return time_is_before_eq_jiffies((unsigned long)rq->fifo_time);
}

/*
 * For the specified data direction, return the next request to
 * dispatch using arrival ordered lists.
 */
static struct request *
cpq_fifo_request(struct cpq_data *cpqd, struct cpq_per_prio *per_prio,
		      enum cpq_data_dir data_dir)
{
	if (list_empty(&per_prio->fifo_list[data_dir]))
		return NULL;

	return rq_entry_fifo(per_prio->fifo_list[data_dir].next);
}

/*
 * For the specified data direction, return the next request to
 * dispatch using sector position sorted lists.
 */
static struct request *
cpq_next_request(struct cpq_data *cpqd, struct cpq_per_prio *per_prio,
		      enum cpq_data_dir data_dir)
{
	return cpq_from_pos(per_prio, data_dir,
				 per_prio->latest_pos[data_dir]);
}

/*
 * Returns true if and only if @rq started after @latest_start where
 * @latest_start is in jiffies.
 */
static bool started_after(struct cpq_data *cpqd, struct request *rq,
			  unsigned long latest_start)
{
	unsigned long start_time = (unsigned long)rq->fifo_time;

	start_time -= cpqd->fifo_expire[rq_data_dir(rq)];

	return time_after(start_time, latest_start);
}

static void cpq_update_group_cost(const struct request *rq, struct cpq_per_group *group)
{
	unsigned int bytes = blk_rq_bytes(rq);
	unsigned int slot = 0;

	while (slot < ARRAY_SIZE(ufs_timecost_table[0]) - 1 && bytes > (4096U << slot))
		slot++;
	group->time_cost += ufs_timecost_table[rq_data_dir(rq)][slot];
}

/*
 * Select the best request according to
 * read/write expire and fifo_batch. Only priority aging should reject
 * recent requests. Changing read_expire while I/O is queued must never
 * postpone ordinary dispatch until the old deadline.
 */
static struct request *__cpq_dispatch_request(struct cpq_data *cpqd,
					     struct cpq_per_prio *per_prio,
					     unsigned long min_age)
{
	struct request *rq, *next_rq;
	enum cpq_data_dir data_dir;
	struct cpq_per_group *cpq_group;

	lockdep_assert_held(&cpqd->lock);

	if (!list_empty(&per_prio->dispatch)) {
		rq = list_first_entry(&per_prio->dispatch, struct request,
				      queuelist);
		if (min_age && started_after(cpqd, rq, jiffies - min_age))
			return NULL;
		list_del_init(&rq->queuelist);
		data_dir = rq_data_dir(rq);
		goto done;
	}

	/*
	 * batches are currently reads XOR writes
	 */
	if (!list_empty(&per_prio->fifo_list[cpqd->last_dir]) &&
	    cpq_check_fifo(per_prio, cpqd->last_dir)) {
		rq = cpq_fifo_request(cpqd, per_prio, cpqd->last_dir);
	} else {
		rq = cpq_next_request(cpqd, per_prio, cpqd->last_dir);
	}

	if (rq && cpqd->batching < cpqd->fifo_batch) {
		/* we have a next request and are still entitled to batch */
		data_dir = rq_data_dir(rq);
		goto dispatch_request;
	}

	/*
	 * at this point we are not running a batch. select the appropriate
	 * data direction (read / write)
	 */

	if (!list_empty(&per_prio->fifo_list[CPQ_READ])) {
		WARN_ON_ONCE(RB_EMPTY_ROOT(&per_prio->sort_list[CPQ_READ]));

		if (cpq_fifo_request(cpqd, per_prio, CPQ_WRITE) &&
		    (cpqd->starved++ >= cpqd->writes_starved))
			goto dispatch_writes;

		data_dir = CPQ_READ;

		goto dispatch_find_request;
	}

	/*
	 * there are either no reads or writes have been starved
	 */

	if (!list_empty(&per_prio->fifo_list[CPQ_WRITE])) {
dispatch_writes:
		WARN_ON_ONCE(RB_EMPTY_ROOT(&per_prio->sort_list[CPQ_WRITE]));

		cpqd->starved = 0;

		data_dir = CPQ_WRITE;

		goto dispatch_find_request;
	}

	return NULL;

dispatch_find_request:
	/*
	 * we are not running a batch, find best request for selected data_dir
	 */
	next_rq = cpq_next_request(cpqd, per_prio, data_dir);
	if (cpq_check_fifo(per_prio, data_dir) || !next_rq) {
		/*
		 * A deadline has expired, the last request was in the other
		 * direction, or we have run out of higher-sectored requests.
		 * Start again from the request with the earliest expiry time.
		 */
		rq = cpq_fifo_request(cpqd, per_prio, data_dir);
	} else {
		/*
		 * The last req was the same dir and we have a next request in
		 * sort order. No expired requests so continue on from here.
		 */
		rq = next_rq;
	}

	if (!rq)
		return NULL;

	cpqd->last_dir = data_dir;
	cpqd->batching = 0;

dispatch_request:
	if (min_age && started_after(cpqd, rq, jiffies - min_age))
		return NULL;

	/*
	 * rq is the selected appropriate request.
	 */
	cpqd->batching++;
	cpq_move_request(cpqd, per_prio, rq);
done:
	cpq_group = rq->elv.priv[1];
	per_prio->latest_pos[data_dir] = blk_rq_pos(rq);
	cpq_update_group_cost(rq, cpq_group);
	per_prio->stats.dispatched++;

	rq->rq_flags |= RQF_STARTED;
	return rq;
}

/*
 * Check whether there are any requests with priority other than CPQ_RT_PRIO
 * that were inserted more than prio_aging_expire jiffies ago.
 */
static struct request *cpq_dispatch_prio_aged_requests(struct cpq_data *cpqd,
							  struct cpq_per_group *cpq_group)
{
	struct request *rq;
	enum cpq_prio prio;
	int prio_cnt;

	lockdep_assert_held(&cpqd->lock);

	prio_cnt = !!cpq_queued(cpqd, cpq_group, CPQ_RT_PRIO) + !!cpq_queued(cpqd, cpq_group, CPQ_BE_PRIO) +
		   !!cpq_queued(cpqd, cpq_group, CPQ_IDLE_PRIO);
	if (prio_cnt < 2)
		return NULL;

	for (prio = CPQ_BE_PRIO; prio <= CPQ_PRIO_MAX; prio++) {
		rq = __cpq_dispatch_request(cpqd, &cpq_group->per_prio[prio],
					   cpqd->prio_aging_expire);
		if (rq)
			return rq;
	}

	return NULL;
}

static bool cpq_has_work_for_prio(struct cpq_per_prio *per_prio)
{
	return !list_empty_careful(&per_prio->dispatch) ||
		!list_empty_careful(&per_prio->fifo_list[CPQ_READ]) ||
		!list_empty_careful(&per_prio->fifo_list[CPQ_WRITE]);
}

static bool cpq_group_no_more_request(struct cpq_per_group *group)
{
	enum cpq_prio p;

	for (p = 0; p <= CPQ_PRIO_MAX; p++)
		if (cpq_has_work_for_prio(&group->per_prio[p]))
			return false;
	return true;
}

static enum hrtimer_restart cpq_idle_slice_timer(struct hrtimer *timer)
{
	struct cpq_data *cpqd = container_of(timer, struct cpq_data, idle_slice_timer);
	unsigned long flags;
	bool kick;

	spin_lock_irqsave(&cpqd->lock, flags);
	kick = cpqd->wait_request;
	cpqd->wait_request = false;
	spin_unlock_irqrestore(&cpqd->lock, flags);

	/* No further foreground arrivals or completions may occur. */
	if (kick)
		blk_mq_run_hw_queues(cpqd->queue, true);
	return HRTIMER_NORESTART;
}

static struct cpq_per_group *cpq_select_group(struct cpq_data *cpqd)
{
	enum cpq_group index = cpqd->in_service_group;
	struct cpq_per_group *group = &cpqd->per_group[index];
	struct cpq_per_group *other = &cpqd->per_group[!index];
	bool empty = cpq_group_no_more_request(group);

	lockdep_assert_held(&cpqd->lock);
	if (cpqd->wait_request && (!empty || group->time_cost >= group->time_out)) {
		hrtimer_try_to_cancel(&cpqd->idle_slice_timer);
		cpqd->wait_request = false;
	}
	if (cpq_group_no_more_request(other))
		return group;

	if (group->time_cost >= group->time_out) {
		group->last_expire_reason = GROUP_TIMEOUT;
		group->time_cost = 0;
	} else if (empty) {
		if (index == FORE_GROUND) {
			if (cpqd->wait_request)
				return group;
			if (cpqd->timer_flag && cpqd->cpq_slice_idle &&
			    atomic_read(&cpqd->outstanding) >= cpqd->io_threshold &&
			    !hrtimer_callback_running(&cpqd->idle_slice_timer)) {
				cpqd->wait_request = true;
				cpqd->timer_flag = false;
				if (cpqd->cpq_log)
					pr_debug_ratelimited("cpq: idle slice %llu ns\n",
							     cpqd->cpq_slice_idle);
				hrtimer_start(&cpqd->idle_slice_timer,
					      ns_to_ktime(cpqd->cpq_slice_idle),
					      HRTIMER_MODE_REL);
				return group;
			}
		}
		group->last_expire_reason = GROUP_NO_MORE_REQUEST;
	} else if (index == BACK_GROUND &&
		   other->last_expire_reason == GROUP_NO_MORE_REQUEST) {
		group->last_expire_reason = GROUP_PREEMPTED;
	} else {
		return group;
	}
	cpqd->in_service_group = !index;
	return other;
}

static struct request *cpq_fb_dispatch_request(struct cpq_data *cpqd, struct cpq_per_group *cpq_group)
{
	struct request *rq;
	enum cpq_prio prio;

	rq = cpq_dispatch_prio_aged_requests(cpqd, cpq_group);
	if (rq)
		return rq;

	/*
	 * Next, dispatch requests in priority order. Ignore lower priority
	 * requests if any higher priority requests are pending.
	 */
	for (prio = 0; prio <= CPQ_PRIO_MAX; prio++) {
		rq = __cpq_dispatch_request(cpqd, &cpq_group->per_prio[prio], 0);
		if (rq || cpq_queued(cpqd, cpq_group, prio))
			return rq;
	}
	return rq;
}

/*
 * Called from blk_mq_run_hw_queue() -> __blk_mq_sched_dispatch_requests().
 *
 * One confusing aspect here is that we get called for a specific
 * hardware queue, but we may return a request that is for a
 * different hardware queue. This is because mq-deadline has shared
 * state for all hardware queues, in terms of sorting, FIFOs, etc.
 */
static struct request *cpq_dispatch_request(struct blk_mq_hw_ctx *hctx)
{
	struct cpq_data *cpqd = hctx->queue->elevator->elevator_data;
	struct cpq_per_group *cpq_group;
	struct request *rq;
	unsigned long irqflags;

	spin_lock_irqsave(&cpqd->lock, irqflags);

	cpq_group = cpq_select_group(cpqd);
	rq = cpq_fb_dispatch_request(cpqd, cpq_group);

	if (rq && cpq_group == &cpqd->per_group[FORE_GROUND])
		cpqd->timer_flag = true;

	spin_unlock_irqrestore(&cpqd->lock, irqflags);

	return rq;
}

/*
 * 'depth' is a number in the range 1..INT_MAX representing a number of
 * requests. Scale it with a factor (1 << bt->sb.shift) / q->nr_requests since
 * 1..(1 << bt->sb.shift) is the range expected by sbitmap_get_shallow().
 * Values larger than q->nr_requests have the same effect as q->nr_requests.
 */
static int cpq_to_word_depth(struct blk_mq_hw_ctx *hctx, unsigned int qdepth)
{
	struct sbitmap_queue *bt = &hctx->sched_tags->bitmap_tags;
	const unsigned int nrr = hctx->queue->nr_requests;

	if (WARN_ON_ONCE(!nrr))
		return 1;
	return DIV_ROUND_UP_ULL((u64)min(qdepth, nrr) << bt->sb.shift, nrr);
}

/*
 * Called by __blk_mq_alloc_request(). The shallow_depth value set by this
 * function is used by __blk_mq_get_tag().
 */
static void cpq_limit_depth(blk_opf_t opf, struct blk_mq_alloc_data *data)
{
	struct cpq_data *cpqd = data->q->elevator->elevator_data;

	/* Do not throttle synchronous reads. */
	if (op_is_sync(opf) && !op_is_write(opf))
		return;

	/*
	 * Throttle asynchronous requests and writes such that these requests
	 * do not block the allocation of synchronous requests.
	 */
	data->shallow_depth = cpq_to_word_depth(data->hctx, READ_ONCE(cpqd->async_depth));
}

/* Called by blk_mq_update_nr_requests(). */
static void cpq_depth_updated(struct blk_mq_hw_ctx *hctx)
{
	struct request_queue *q = hctx->queue;
	struct cpq_data *cpqd = q->elevator->elevator_data;
	struct blk_mq_tags *tags = hctx->sched_tags;

	WRITE_ONCE(cpqd->async_depth, q->nr_requests);

	sbitmap_queue_min_shallow_depth(&tags->bitmap_tags, 1);
}

/* Called by blk_mq_init_hctx() and blk_mq_init_sched(). */
static int cpq_init_hctx(struct blk_mq_hw_ctx *hctx, unsigned int hctx_idx)
{
	cpq_depth_updated(hctx);
	return 0;
}

static void cpq_exit_sched(struct elevator_queue *e)
{
	struct cpq_data *cpqd = e->elevator_data;
	enum cpq_prio prio;
	enum cpq_group group;

	hrtimer_cancel(&cpqd->idle_slice_timer);
	for (group = 0; group < GROUND_NUM; group++) {
		for (prio = 0; prio <= CPQ_PRIO_MAX; prio++) {
			struct cpq_per_prio *per_prio = &cpqd->per_group[group].per_prio[prio];
			const struct io_stats_per_prio *stats = &per_prio->stats;
			uint32_t queued;

			WARN_ON_ONCE(!list_empty(&per_prio->dispatch));
			WARN_ON_ONCE(!list_empty(&per_prio->fifo_list[CPQ_READ]));
			WARN_ON_ONCE(!list_empty(&per_prio->fifo_list[CPQ_WRITE]));

			spin_lock_irq(&cpqd->lock);
			queued = cpq_queued(cpqd, &cpqd->per_group[group], prio);
			spin_unlock_irq(&cpqd->lock);

			WARN_ONCE(queued != 0,
				"statistics for group %s priority %d: i %u m %u d %u c %u\n",
				group ? "back" : "fore",
				prio, stats->inserted, stats->merged,
				stats->dispatched, atomic_read(&stats->completed));
		}
	}

	WARN_ON_ONCE(atomic_read(&cpqd->outstanding));
	kfree(cpqd);
}

/*
 * initialize elevator private data (cpq_data).
 */
static int cpq_init_sched(struct request_queue *q, struct elevator_type *e)
{
	struct cpq_data *cpqd;
	struct elevator_queue *eq;
	enum cpq_prio prio;
	enum cpq_group group;
	int ret = -ENOMEM;

	/* This port implements the phone's conventional UFS queues only. */
	if (blk_queue_is_zoned(q))
		return -EOPNOTSUPP;

	eq = elevator_alloc(q, e);
	if (!eq)
		return ret;

	cpqd = kzalloc_node(sizeof(*cpqd), GFP_KERNEL, q->node);
	if (!cpqd)
		goto put_eq;

	eq->elevator_data = cpqd;

	for (group = 0; group < GROUND_NUM; group++) {
		for (prio = 0; prio <= CPQ_PRIO_MAX; prio++) {
			struct cpq_per_prio *per_prio = &cpqd->per_group[group].per_prio[prio];

			INIT_LIST_HEAD(&per_prio->dispatch);
			INIT_LIST_HEAD(&per_prio->fifo_list[CPQ_READ]);
			INIT_LIST_HEAD(&per_prio->fifo_list[CPQ_WRITE]);
			per_prio->sort_list[CPQ_READ] = RB_ROOT;
			per_prio->sort_list[CPQ_WRITE] = RB_ROOT;
		}
	}

	hrtimer_init(&cpqd->idle_slice_timer, CLOCK_MONOTONIC,
		     HRTIMER_MODE_REL);
	cpqd->idle_slice_timer.function = cpq_idle_slice_timer;

	cpqd->fifo_expire[CPQ_READ] = read_expire;
	cpqd->fifo_expire[CPQ_WRITE] = write_expire;
	cpqd->writes_starved = writes_starved;
	cpqd->front_merges = 1;
	cpqd->last_dir = CPQ_WRITE;
	cpqd->fifo_batch = fifo_batch;
	cpqd->prio_aging_expire = prio_aging_expire;
	cpqd->per_group[FORE_GROUND].time_out = 4000;
	cpqd->per_group[BACK_GROUND].time_out = 1000;
	cpqd->cpq_slice_idle = NSEC_PER_MSEC;
	cpqd->io_threshold = 8;
	cpqd->queue = q;
	atomic_set(&cpqd->outstanding, 0);

	spin_lock_init(&cpqd->lock);

	/* We dispatch from request queue wide instead of hw queue */
	blk_queue_flag_set(QUEUE_FLAG_SQ_SCHED, q);

	q->elevator = eq;
	return 0;

put_eq:
	kobject_put(&eq->kobj);
	return ret;
}

/*
 * Try to merge @bio into an existing request. If @bio has been merged into
 * an existing request, store the pointer to that request into *@rq.
 */
static int cpq_request_merge(struct request_queue *q, struct request **rq,
			    struct bio *bio)
{
	struct cpq_data *cpqd = q->elevator->elevator_data;
	const enum cpq_prio prio = cpq_priority(bio->bi_ioprio);
	sector_t sector = bio_end_sector(bio);
	struct request *__rq;
	enum cpq_group group;

	if (!cpqd->front_merges)
		return ELEVATOR_NO_MERGE;

	for (group = 0; group < GROUND_NUM; group++) {
		struct cpq_per_prio *owner = &cpqd->per_group[group].per_prio[prio];

		__rq = elv_rb_find(&owner->sort_list[bio_data_dir(bio)], sector);
		if (!__rq || WARN_ON_ONCE(sector != blk_rq_pos(__rq)))
			continue;
		if (elv_bio_merge_ok(__rq, bio)) {
			*rq = __rq;
			if (blk_discard_mergable(__rq))
				return ELEVATOR_DISCARD_MERGE;
			return ELEVATOR_FRONT_MERGE;
		}
	}

	return ELEVATOR_NO_MERGE;
}

/*
 * Attempt to merge a bio into an existing request. This function is called
 * before @bio is associated with a request.
 */
static bool cpq_bio_merge(struct request_queue *q, struct bio *bio,
		unsigned int nr_segs)
{
	struct cpq_data *cpqd = q->elevator->elevator_data;
	struct request *free = NULL;
	bool ret;
	unsigned long irqflags;

	spin_lock_irqsave(&cpqd->lock, irqflags);
	ret = blk_mq_sched_try_merge(q, bio, nr_segs, &free);
	spin_unlock_irqrestore(&cpqd->lock, irqflags);

	if (free)
		blk_mq_free_request(free);

	return ret;
}

/*
 * add rq to rbtree and fifo
 */
static void cpq_insert_request(struct blk_mq_hw_ctx *hctx, struct request *rq,
			      blk_insert_t flags, struct list_head *free)
{
	struct request_queue *q = hctx->queue;
	struct cpq_data *cpqd = q->elevator->elevator_data;
	const enum cpq_data_dir data_dir = rq_data_dir(rq);
	struct cpq_per_prio *per_prio;

	per_prio = cpq_account_request(cpqd, rq);

	if (blk_mq_sched_try_insert_merge(q, rq, free))
		return;

	trace_block_rq_insert(rq);

	if (flags & BLK_MQ_INSERT_AT_HEAD) {
		list_add(&rq->queuelist, &per_prio->dispatch);
		rq->fifo_time = jiffies;
	} else {
		struct list_head *insert_before;

		cpq_add_rq_rb(per_prio, rq);

		if (rq_mergeable(rq)) {
			elv_rqhash_add(q, rq);
			if (!q->last_merge)
				q->last_merge = rq;
		}

		/*
		 * set expire time and add to fifo list
		 */
		rq->fifo_time = jiffies + cpqd->fifo_expire[data_dir];
		insert_before = &per_prio->fifo_list[data_dir];
		list_add_tail(&rq->queuelist, insert_before);
	}
}

/*
 * Called from blk_mq_insert_request() or blk_mq_dispatch_plug_list().
 */
static void cpq_insert_requests(struct blk_mq_hw_ctx *hctx,
			       struct list_head *list,
			       blk_insert_t flags)
{
	struct request_queue *q = hctx->queue;
	struct cpq_data *cpqd = q->elevator->elevator_data;
	LIST_HEAD(free);
	unsigned long irqflags;

	spin_lock_irqsave(&cpqd->lock, irqflags);
	while (!list_empty(list)) {
		struct request *rq;

		rq = list_first_entry(list, struct request, queuelist);
		list_del_init(&rq->queuelist);
		cpq_insert_request(hctx, rq, flags, &free);
	}
	spin_unlock_irqrestore(&cpqd->lock, irqflags);

	blk_mq_free_requests(&free);
}

/* Callback from inside blk_mq_rq_ctx_init(). */
static void cpq_prepare_request(struct request *rq)
{
	rq->elv.priv[0] = NULL;
	rq->elv.priv[1] = NULL;
}

/*
 * Callback from inside blk_mq_free_request().
 */
static void cpq_finish_request(struct request *rq)
{
	struct cpq_data *cpqd = rq->q->elevator->elevator_data;
	struct cpq_per_prio *per_prio = rq->elv.priv[0];

	/* Bypassed requests never received a scheduler owner. */
	if (!per_prio)
		return;
	atomic_inc(&per_prio->stats.completed);
	atomic_dec(&cpqd->outstanding);
	cpq_prepare_request(rq);
}

static bool cpq_has_work(struct blk_mq_hw_ctx *hctx)
{
	struct cpq_data *cpqd = hctx->queue->elevator->elevator_data;
	enum cpq_prio prio;
	enum cpq_group group;

	for (group = 0; group < GROUND_NUM; group++) {
		for (prio = 0; prio <= CPQ_PRIO_MAX; prio++)
			if (cpq_has_work_for_prio(&cpqd->per_group[group].per_prio[prio]))
				return true;
	}

	return false;
}

/*
 * sysfs parts below
 */
#define SHOW_INT(__FUNC, __VAR)						\
static ssize_t __FUNC(struct elevator_queue *e, char *page)		\
{									\
	struct cpq_data *cpqd = e->elevator_data;			\
									\
	return sysfs_emit(page, "%u\n", (unsigned int)(__VAR));				\
}
#define SHOW_JIFFIES(__FUNC, __VAR) SHOW_INT(__FUNC, jiffies_to_msecs(READ_ONCE(__VAR)))
SHOW_JIFFIES(cpq_read_expire_show, cpqd->fifo_expire[CPQ_READ]);
SHOW_JIFFIES(cpq_write_expire_show, cpqd->fifo_expire[CPQ_WRITE]);
SHOW_JIFFIES(cpq_prio_aging_expire_show, cpqd->prio_aging_expire);
SHOW_INT(cpq_fore_timeout_show, READ_ONCE(cpqd->per_group[FORE_GROUND].time_out));
SHOW_INT(cpq_back_timeout_show, READ_ONCE(cpqd->per_group[BACK_GROUND].time_out));
SHOW_INT(cpq_writes_starved_show, READ_ONCE(cpqd->writes_starved));
SHOW_INT(cpq_front_merges_show, READ_ONCE(cpqd->front_merges));
SHOW_INT(cpq_async_depth_show, READ_ONCE(cpqd->async_depth));
SHOW_INT(cpq_fifo_batch_show, READ_ONCE(cpqd->fifo_batch));
SHOW_INT(cpq_cpq_log_show, READ_ONCE(cpqd->cpq_log));
SHOW_INT(cpq_io_threshold_show, READ_ONCE(cpqd->io_threshold));
#undef SHOW_INT
#undef SHOW_JIFFIES

#define STORE_FUNCTION(__FUNC, __PTR, MIN, MAX, TO_JIFFIES)			\
static ssize_t __FUNC(struct elevator_queue *e, const char *page, size_t count)	\
{									\
	struct cpq_data *cpqd = e->elevator_data;			\
	int __data, __ret;						\
									\
	__ret = kstrtoint(page, 0, &__data);				\
	if (__ret < 0)							\
		return __ret;						\
	if (__data < (MIN))						\
		__data = (MIN);						\
	else if (__data > (MAX))					\
		__data = (MAX);						\
	spin_lock_irq(&cpqd->lock);					\
	WRITE_ONCE(*(__PTR), (TO_JIFFIES) ? msecs_to_jiffies(__data) :	\
		   (unsigned int)__data);				\
	spin_unlock_irq(&cpqd->lock);					\
	return count;							\
}
#define STORE_INT(__FUNC, __PTR, MIN, MAX)				\
	STORE_FUNCTION(__FUNC, __PTR, MIN, MAX, false)
#define STORE_JIFFIES(__FUNC, __PTR, MIN, MAX)				\
	STORE_FUNCTION(__FUNC, __PTR, MIN, MAX, true)
STORE_JIFFIES(cpq_read_expire_store, &cpqd->fifo_expire[CPQ_READ], 0, INT_MAX);
STORE_JIFFIES(cpq_write_expire_store, &cpqd->fifo_expire[CPQ_WRITE], 0, INT_MAX);
STORE_JIFFIES(cpq_prio_aging_expire_store, &cpqd->prio_aging_expire, 0, INT_MAX);
STORE_INT(cpq_fore_timeout_store, &cpqd->per_group[FORE_GROUND].time_out, 0, INT_MAX);
STORE_INT(cpq_back_timeout_store, &cpqd->per_group[BACK_GROUND].time_out, 0, INT_MAX);
STORE_INT(cpq_writes_starved_store, &cpqd->writes_starved, 0, INT_MAX);
STORE_INT(cpq_front_merges_store, &cpqd->front_merges, 0, 1);
STORE_INT(cpq_async_depth_store, &cpqd->async_depth, 1, INT_MAX);
STORE_INT(cpq_fifo_batch_store, &cpqd->fifo_batch, 0, INT_MAX);
STORE_INT(cpq_cpq_log_store, &cpqd->cpq_log, 0, INT_MAX);
STORE_INT(cpq_io_threshold_store, &cpqd->io_threshold, 0, INT_MAX);
#undef STORE_FUNCTION
#undef STORE_INT
#undef STORE_JIFFIES

static ssize_t cpq_slice_idle_store(struct elevator_queue *e, const char *page,
				    size_t count)
{
	struct cpq_data *cpqd = e->elevator_data;
	bool kick;
	int value, ret;

	ret = kstrtoint(page, 0, &value);
	if (ret)
		return ret;
	spin_lock_irq(&cpqd->lock);
	WRITE_ONCE(cpqd->cpq_slice_idle, (u64)max(value, 0) * NSEC_PER_MSEC);
	kick = cpqd->wait_request;
	if (kick) {
		hrtimer_try_to_cancel(&cpqd->idle_slice_timer);
		cpqd->wait_request = false;
	}
	spin_unlock_irq(&cpqd->lock);
	if (kick)
		blk_mq_run_hw_queues(cpqd->queue, true);
	return count;
}

static ssize_t cpq_slice_idle_show(struct elevator_queue *e, char *page)
{
	struct cpq_data *cpqd = e->elevator_data;

	return sysfs_emit(page, "%llu\n",
			  div_u64(READ_ONCE(cpqd->cpq_slice_idle), NSEC_PER_MSEC));
}

#define CPQ_ATTR(name) \
	__ATTR(name, 0644, cpq_##name##_show, cpq_##name##_store)

static struct elv_fs_entry cpq_attrs[] = {
	CPQ_ATTR(read_expire),
	CPQ_ATTR(write_expire),
	CPQ_ATTR(writes_starved),
	CPQ_ATTR(front_merges),
	CPQ_ATTR(async_depth),
	CPQ_ATTR(fifo_batch),
	CPQ_ATTR(prio_aging_expire),
	CPQ_ATTR(fore_timeout),
	CPQ_ATTR(back_timeout),
	CPQ_ATTR(cpq_log),
	CPQ_ATTR(slice_idle),
	CPQ_ATTR(io_threshold),
	__ATTR_NULL
};

static struct elevator_type iosched_cpq_mq = {
	.ops = {
		.depth_updated		= cpq_depth_updated,
		.limit_depth		= cpq_limit_depth,
		.insert_requests	= cpq_insert_requests,
		.dispatch_request	= cpq_dispatch_request,
		.prepare_request	= cpq_prepare_request,
		.finish_request		= cpq_finish_request,
		.next_request		= elv_rb_latter_request,
		.former_request		= elv_rb_former_request,
		.bio_merge		= cpq_bio_merge,
		.request_merge		= cpq_request_merge,
		.requests_merged	= cpq_merged_requests,
		.request_merged		= cpq_request_merged,
		.has_work		= cpq_has_work,
		.init_sched		= cpq_init_sched,
		.exit_sched		= cpq_exit_sched,
		.init_hctx		= cpq_init_hctx,
	},

	.elevator_attrs = cpq_attrs,
	.elevator_name = "cpq",
	.elevator_alias = "cpq",
	.elevator_owner = THIS_MODULE,
};
MODULE_ALIAS("cpq-iosched");

static int __init cpq_init(void)
{
	return elv_register(&iosched_cpq_mq);
}

static void __exit cpq_exit(void)
{
	elv_unregister(&iosched_cpq_mq);
}

module_init(cpq_init);
module_exit(cpq_exit);

MODULE_AUTHOR("wangshuai12@xiaomi.com");
MODULE_LICENSE("GPL");
MODULE_DESCRIPTION("Command Priority Queueing I/O scheduler");
