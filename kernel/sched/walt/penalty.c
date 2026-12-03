// SPDX-License-Identifier: GPL-2.0-only
/*
 * Copyright (c) 2023, Qualcomm Innovation Center, Inc. All rights reserved.
 * Based on kernel/sched/walt/penalty.c from MiCode's annibale-w-oss.
 */

#include <linux/delay.h>
#include <linux/kobject.h>
#include <linux/math64.h>
#include <linux/module.h>
#include <linux/sched.h>
#include <linux/sched/clock.h>
#include <linux/spinlock.h>
#include <linux/sysctl.h>
#include <trace/hooks/dtask.h>
#include <trace/hooks/sched.h>

#define MIN_SLEEP_NS		200000ULL
#define MAX_SLEEP_NS		2000000ULL
#define FRAME_MARGIN_NS		100000ULL
#define INACTIVE_NS		(5ULL * NSEC_PER_SEC)

struct penalty_status {
	pid_t pid;
	u64 count;
	u64 last;
	u64 frame_end;
	u64 last_sleep;
};

static DEFINE_RAW_SPINLOCK(penalty_lock);
static struct penalty_status slots[2];
static atomic64_t frame_time_ns = ATOMIC64_INIT(0);
static atomic_t game_pid = ATOMIC_INIT(0);
static int penalty_headroom = FRAME_MARGIN_NS;
static int sched_auto_penalty;

static struct penalty_status *penalty_slot(pid_t pid, u64 now)
{
	struct penalty_status *victim = &slots[0];
	int i;

	for (i = 0; i < ARRAY_SIZE(slots); i++) {
		struct penalty_status *slot = &slots[i];

		if (slot->pid == pid && slot->count)
			return slot;
		if (slot->last && now > slot->last && now - slot->last > INACTIVE_NS)
			slot->count = 1;
		if (slot->count <= victim->count)
			victim = slot;
	}
	*victim = (struct penalty_status){ .pid = pid, .count = 1 };
	return victim;
}

static u64 penalty_sleep_ns(struct penalty_status *slot, u64 now, u64 frame)
{
	u64 sleep = slot->last_sleep / 2;

	if (slot->last && now < slot->last)
		slot->frame_end = 0;
	if (slot->last && now > slot->last && now - slot->last > MAX_SLEEP_NS) {
		sleep = (now - slot->last) / 2;
		slot->frame_end = slot->last + frame - FRAME_MARGIN_NS;
	}
	slot->last_sleep = clamp_t(u64, sleep, MIN_SLEEP_NS, MAX_SLEEP_NS);
	if (now >= slot->frame_end)
		return 0;
	sleep = max_t(u64, slot->last_sleep, READ_ONCE(penalty_headroom));
	return min(sleep, slot->frame_end - now);
}

static void penalty_before_yield(void *unused, long *skip)
{
	struct penalty_status *slot;
	unsigned long flags;
	u64 now, sleep, us;
	u64 frame = atomic64_read(&frame_time_ns);
	pid_t target = atomic_read(&game_pid);

	if (!(READ_ONCE(sched_auto_penalty) & 3) || !frame ||
	    (target && target != current->tgid))
		return;
	*skip = 1;

	raw_spin_lock_irqsave(&penalty_lock, flags);
	now = sched_clock();
	slot = penalty_slot(current->pid, now);
	slot->count++;
	sleep = penalty_sleep_ns(slot, now, frame);
	raw_spin_unlock_irqrestore(&penalty_lock, flags);

	us = div_u64(sleep, NSEC_PER_USEC);
	if (us)
		usleep_range_state(us, us, TASK_IDLE);

	raw_spin_lock_irqsave(&penalty_lock, flags);
	now = sched_clock();
	penalty_slot(current->pid, now)->last = now;
	raw_spin_unlock_irqrestore(&penalty_lock, flags);
}

static void penalty_task_exit(void *unused, struct task_struct *p)
{
	unsigned long flags;
	int i;

	atomic_cmpxchg(&game_pid, p->pid, 0);
	raw_spin_lock_irqsave(&penalty_lock, flags);
	for (i = 0; i < ARRAY_SIZE(slots); i++)
		if (slots[i].pid == p->pid)
			slots[i] = (struct penalty_status){};
	raw_spin_unlock_irqrestore(&penalty_lock, flags);
}

static ssize_t penalty_headroom_show(struct kobject *kobj,
				     struct kobj_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", READ_ONCE(penalty_headroom));
}

static ssize_t penalty_headroom_store(struct kobject *kobj,
				      struct kobj_attribute *attr, const char *buf,
				      size_t count)
{
	int value, ret = kstrtoint(buf, 0, &value);

	if (ret)
		return ret;
	if (value < 0)
		return -EINVAL;
	WRITE_ONCE(penalty_headroom, value);
	return count;
}

static ssize_t fps_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	u64 frame = atomic64_read(&frame_time_ns);
	unsigned int fps = frame ? div64_u64(NSEC_PER_SEC, frame) : 0;

	return sysfs_emit(buf, "%u\n", fps);
}

static ssize_t fps_store(struct kobject *kobj, struct kobj_attribute *attr,
			 const char *buf, size_t count)
{
	unsigned int value;
	int ret = kstrtouint(buf, 0, &value);

	if (ret)
		return ret;
	if (value > 240)
		return -EINVAL;
	atomic64_set(&frame_time_ns, value ? div_u64(NSEC_PER_SEC, value) : 0);
	return count;
}

static ssize_t target_pid_show(struct kobject *kobj, struct kobj_attribute *attr, char *buf)
{
	return sysfs_emit(buf, "%d\n", atomic_read(&game_pid));
}

static ssize_t target_pid_store(struct kobject *kobj, struct kobj_attribute *attr,
			       const char *buf, size_t count)
{
	int value, ret = kstrtoint(buf, 0, &value);

	if (ret)
		return ret;
	if (value < 0)
		return -EINVAL;
	atomic_set(&game_pid, value);
	return count;
}

static struct kobj_attribute penalty_headroom_attr = __ATTR_RW(penalty_headroom);
static struct kobj_attribute fps_attr = __ATTR_RW(fps);
static struct kobj_attribute target_pid_attr = __ATTR_RW(target_pid);
static struct attribute *penalty_attrs[] = {
	&penalty_headroom_attr.attr,
	&fps_attr.attr,
	&target_pid_attr.attr,
	NULL,
};
static const struct attribute_group penalty_group = {
	.name = "parameters",
	.attrs = penalty_attrs,
};

static int max_penalty = 128;
static struct ctl_table penalty_table[] = {
	{
		.procname	= "sched_auto_penalty",
		.data		= &sched_auto_penalty,
		.maxlen		= sizeof(sched_auto_penalty),
		.mode		= 0644,
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= SYSCTL_ZERO,
		.extra2		= &max_penalty,
	},
	{}
};

static int __init penalty_init(void)
{
	struct ctl_table_header *hdr;
	struct kobject *root;
	int ret;

	root = kobject_create_and_add("sched_penalty", kernel_kobj);
	if (!root)
		return -ENOMEM;
	ret = sysfs_create_group(root, &penalty_group);
	if (ret)
		goto put_root;
	hdr = register_sysctl("walt", penalty_table);
	if (!hdr) {
		ret = -ENOMEM;
		goto remove_group;
	}
	ret = register_trace_android_vh_exit_check(penalty_task_exit, NULL);
	if (ret)
		goto remove_sysctl;

	/* This restricted hook is permanent. Install it last and keep the module resident. */
	ret = register_trace_android_rvh_before_do_sched_yield(penalty_before_yield, NULL);
	if (!ret)
		return 0;
	unregister_trace_android_vh_exit_check(penalty_task_exit, NULL);
	tracepoint_synchronize_unregister();
remove_sysctl:
	unregister_sysctl_table(hdr);
remove_group:
	sysfs_remove_group(root, &penalty_group);
put_root:
	kobject_put(root);
	return ret > 0 ? -ret : ret;
}
module_init(penalty_init);

MODULE_DESCRIPTION("QTI WALT optimization module");
MODULE_LICENSE("GPL v2");
MODULE_SOFTDEP("post: sched-walt");
MODULE_SOFTDEP("post: msm_performance");
