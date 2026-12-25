/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_CGROUP_FREEZER_GUARD_H
#define _LINUX_CGROUP_FREEZER_GUARD_H

struct cgroup_taskset;

/*
 * Optional legacy freezer migration check. Called under cgroup_mutex.
 * The callback is read-only and must not require a cancel_attach handler.
 * Call unregister before the module goes away, outside cgroup_mutex.
 */
typedef int (*freezer_attach_guard_t)(struct cgroup_taskset *tset);

int freezer_register_attach_guard(freezer_attach_guard_t guard);
void freezer_unregister_attach_guard(freezer_attach_guard_t guard);

#endif
