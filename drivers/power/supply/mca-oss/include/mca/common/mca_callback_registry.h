/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _MCA_CALLBACK_REGISTRY_H_
#define _MCA_CALLBACK_REGISTRY_H_

#include <linux/errno.h>
#include <linux/spinlock.h>
#include <linux/srcu.h>

struct mca_callback_slot {
	const void *ops;
	void *data;
};

struct mca_callback_registry {
	spinlock_t lock;
	struct srcu_struct *srcu;
	struct mca_callback_slot *slots;
	unsigned int count;
};

#define DEFINE_MCA_CALLBACK_REGISTRY(name, nr)				\
	DEFINE_STATIC_SRCU(name##_srcu);					\
	static struct mca_callback_slot name##_slots[nr];			\
	static struct mca_callback_registry name = {				\
		.lock = __SPIN_LOCK_UNLOCKED(name.lock), .srcu = &name##_srcu,	\
		.slots = name##_slots, .count = nr,				\
	}

struct mca_callback_ref {
	void *data;
	int idx;
};

static inline int mca_callback_register(struct mca_callback_registry *reg,
		unsigned int id, const void *ops, void *data)
{
	unsigned long flags;
	int ret = 0;

	if (id >= reg->count || !ops)
		return -EINVAL;
	spin_lock_irqsave(&reg->lock, flags);
	if (reg->slots[id].ops) {
		ret = -EBUSY;
	} else {
		reg->slots[id].ops = ops;
		reg->slots[id].data = data;
	}
	spin_unlock_irqrestore(&reg->lock, flags);
	return ret;
}

/* Provider teardown context only: never wait for a callback from inside it. */
static inline int mca_callback_unregister(struct mca_callback_registry *reg,
		unsigned int id, const void *ops, void *data)
{
	unsigned long flags;

	if (id >= reg->count || !ops)
		return -EINVAL;
	spin_lock_irqsave(&reg->lock, flags);
	if (reg->slots[id].ops != ops || reg->slots[id].data != data) {
		spin_unlock_irqrestore(&reg->lock, flags);
		return -ENOENT;
	}
	reg->slots[id].ops = NULL;
	reg->slots[id].data = NULL;
	spin_unlock_irqrestore(&reg->lock, flags);
	synchronize_srcu(reg->srcu);
	return 0;
}

/* Snapshot the pair together. Only the SRCU reader spans a sleeping callback. */
static inline const void *mca_callback_get(struct mca_callback_registry *reg,
		unsigned int id, struct mca_callback_ref *ref)
{
	unsigned long flags;
	const void *ops = NULL;

	ref->idx = srcu_read_lock(reg->srcu);
	ref->data = NULL;
	if (id < reg->count) {
		spin_lock_irqsave(&reg->lock, flags);
		ops = reg->slots[id].ops;
		ref->data = reg->slots[id].data;
		spin_unlock_irqrestore(&reg->lock, flags);
	}
	return ops;
}

static inline void mca_callback_put(struct mca_callback_registry *reg,
		struct mca_callback_ref *ref)
{
	srcu_read_unlock(reg->srcu, ref->idx);
}
#endif
