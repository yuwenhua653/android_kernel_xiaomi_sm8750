/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef _LINUX_SCHED_MI_CAM_H
#define _LINUX_SCHED_MI_CAM_H

#include <linux/types.h>

typedef u64 (*micam_cpu_cycles_calibration_f)(u64 wallclock, int cpu,
					     u64 cycles_delta);

/*
 * Single camera-scheduler client. The callback runs under the rq lock and
 * must not sleep. Registration and unregistration run in process context.
 * After unregister returns the client may release its callback and state.
 */
void register_micam_cpu_cycles_calibration_hook(micam_cpu_cycles_calibration_f f);
void unregister_micam_cpu_cycles_calibration_hook(void);

#endif
