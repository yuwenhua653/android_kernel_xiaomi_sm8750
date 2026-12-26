// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef uint32_t u32;
#define ADSPSLEEPMON_SYSMONSTATS_EVENTS_FEATURE_ID 2
#define ADSPSLEEPMON_SLEEPSTATS_ADSP_SMEM_ID 0
#define ADSPSLEEPMON_SLEEPSTATS_ADSP_LPI_SMEM_ID 1
#define ADSPSLEEPMON_DSPPMSTATS_SMEM_ID 2
#define ADSPSLEEPMON_SYSMONSTATS_SMEM_ID 3
#define ADSPSLEEPMON_SMEM_ADSP_PID 2
#define ADSPSLEEPMON_LPM_WAIT_TIME 5
#define ADSPSLEEPMON_LPI_WAIT_TIME 15
#define ADSPSLEEPMON_LPM_WAIT_TIME_OVERALL 60
#define ADSPSLEEPMON_MIN_REQUIRED_RESUMES 5
#define WAIT_FOR_DSPPM_CLIENTDATA_TIMEOUT 100
#define READ_ONCE(a) (a)
#define WRITE_ONCE(a,b) ((a) = (b))
#define ERR_PTR(a) ((void *)(intptr_t)(a))
#define PTR_ERR(a) ((int)(intptr_t)(a))
#define IS_ERR(a) ((uintptr_t)(a) > (uintptr_t)-4096)
#define IS_ERR_OR_NULL(a) (!(a) || IS_ERR(a))
#define IS_ALIGNED(a,b) (!((a) % (b)))
#define smp_store_release(a,b) (*(a) = (b))
#define __arch_counter_get_cntvct() 37
#define U8_MAX UINT8_MAX
#define EPROBE_DEFER 517
#define mutex_init(a) ((void)0)
#define mutex_lock(a) ((void)0)
#define mutex_unlock(a) ((void)0)
#define down_write(a) ((void)0)
#define up_write(a) ((void)0)
#define spin_lock_init(a) ((void)0)
#define spin_lock_irqsave(a,f) ((f) = 1)
#define spin_unlock_irqrestore(a,f) assert(f)
#define INIT_HLIST_HEAD(a) ((void)0)
#define kzalloc(n,f) calloc(1, n)
#define kfree(p) free(p)
#define THIS_MODULE 1
#define dev_info(...) ((void)0)
#define adsp_sleepmon_ssr_notifier 1
#define of_property_read_bool(a,b) false
#define of_property_read_u32(a,b,v) do { if (!strcmp(b, "qcom,rproc-handle")) *(v) = 1; } while (0)
#define of_get_available_child_count(a) 1
#define devm_of_platform_populate(a) (++populated, 0)
struct sleep_stats { u32 n[8]; };
struct dsppm_stats { u32 n[13]; };
struct sysmon_event_stats { u32 n[8]; };
struct sleepmon_qdsppm_clients { unsigned char result; };
struct device { int of_node; };
struct platform_device { struct device dev; };
struct rpmsg_device { struct device dev; };
struct cdev { int owner, kobj; const int *ops; };
static int fops;
static int failure, smem_bad, short_smem, populated, queried, printed;
static bool sleepmon_ready, sleepmon_bound, timer_stopped;
static unsigned long sleepmon_generation;
static struct adspsleepmon {
	u32 lpm_wait_time, lpi_wait_time, lpm_wait_time_overall, min_required_resumes;
	bool b_config_panic_lpm, b_config_panic_lpi, b_config_adsp_panic_lpm;
	bool b_config_adsp_panic_lpi, b_config_adsp_panic_lpm_overall, b_config_adsp_ssr_enable;
	bool b_panic_lpm, b_panic_lpi, smem_init_done, ssr_requested;
	u32 adsp_version, adsp_rproc_phandle, backup_lpm_timestamp;
	void *adsp_rproc, *worker_task, *notifier, *class, *dev, *debugfs_dir;
	struct rpmsg_device *rpmsgdev;
	struct sleep_stats *lpm_stats, *lpi_stats, backup_lpm_stats;
	struct dsppm_stats *dsppm_stats;
	struct sysmon_event_stats *sysmon_event_stats;
	struct sleepmon_qdsppm_clients *reply;
	struct cdev *cdev;
	struct { int notifier_call; } nb;
	int sem, devno;
} g_adspsleepmon;
static u32 memory[4][16];
static void *qcom_smem_get(int pid, unsigned int id, size_t *size)
{
	assert(pid == 2 && id < 4);
	if ((int)id == smem_bad)
		return ERR_PTR(-ENOENT);
	*size = (int)id == short_smem ? 1 : sizeof(memory[id]);
	return memory[id];
}

static int live[13], sem;
static struct cdev chr;
static int acquire(int id)
{
	assert(!live[id]);
	if (failure == id)
		return -EIO;
	live[id] = 1;
	return 0;
}
static void drop(int id)
{
	assert(live[id]);
	live[id] = 0;
}
static void *get(int id)
{
	return acquire(id) ? ERR_PTR(-EIO) : &live[id];
}
#define timer_setup(a,b,c) (timer_stopped = false)
#define timer_shutdown_sync(a) (timer_stopped = true)
#define kthread_run(a,b,c) get(2)
#define kthread_stop(a) do { assert(timer_stopped); drop(2); } while (0)
#define register_pm_notifier(a) acquire(3)
#define unregister_pm_notifier(a) drop(3)
#define qcom_register_ssr_notifier(a,b) get(4)
#define qcom_unregister_ssr_notifier(a,b) drop(4)
#define register_rpmsg_driver(a) acquire(5)
#define unregister_rpmsg_driver(a) drop(5)
#define alloc_chrdev_region(a,b,c,d) acquire(6)
#define unregister_chrdev_region(a,b) drop(6)
#define class_create(a) get(7)
#define class_destroy(a) drop(7)
#define cdev_alloc() (acquire(8) ? NULL : &chr)
#define kobject_put(a) drop(8)
#define cdev_add(a,b,c) acquire(9)
#define cdev_del(a) do { drop(9); drop(8); } while (0)
#define device_create(a,b,c,d,e) get(10)
#define device_destroy(a,b) drop(10)
#define sleepmon_create_debugfs(dev) ((void)(dev), (void)acquire(11))
#define debugfs_remove_recursive(a) do { if (live[11]) drop(11); } while (0)
#define rproc_get_by_phandle(a) (acquire(1) ? NULL : &live[1])
#define qcom_rproc_update_recovery_status(a,b,c) ((void)0)
#define rproc_put(a) do { assert(!live[2] && !live[4] && !live[5]); drop(1); } while (0)
#define init_completion(a) ((void)0)
#define complete(a) (++sem)
#define reinit_completion(a) (sem = 0)
#define wait_for_completion_timeout(a,b) (assert((b) == 100), sem)
#define print_complete_dsppm_info(r) do { assert((r)->result == 4); printed++; } while (0)
static void sleepmon_finish_reply(const struct sleepmon_qdsppm_clients *data);
static int sleepmon_get_dsppm_client_stats(void)
{
	struct sleepmon_qdsppm_clients value = { 4 };

	if (queried == 1)
		sleepmon_finish_reply(&value);
	if (queried == 2)
		sleepmon_finish_reply(NULL);
	return queried == 3 ? -EIO : 0;
}
/* IMPLEMENTATION */
int main(void)
{
	struct adspsleepmon *me = &g_adspsleepmon;
	struct platform_device pdev = {};
	struct rpmsg_device rp = {}, duplicate = { .dev.of_node = 1 };
	u32 rec[12] = { (1u << 28) | (8u << 16), 0, (2u << 28) | (36u << 16) };
	int i, id, ret;

	assert((void *)sleepmon_find_events(rec, 44) == rec + 3);
	for (i = 0; i < 44; i++)
		assert(!sleepmon_find_events(rec, (size_t)i));
	assert(!sleepmon_find_events((char *)rec + 1, 44));
	for (i = 0; i < 4096; i++) {
		rec[0] = (u32)i << 16;
		assert(!!sleepmon_find_events(rec, 44) == (i == 8));
		rec[0] |= 2u << 28;
		assert(!!sleepmon_find_events(rec, 44) ==
		       (i >= 36 && i <= 44 && !(i % 4)));
	}
	for (failure = 1; failure <= 11; failure++) {
		ret = adspsleepmon_driver_probe(&pdev);
		if (failure <= 10) {
			assert(ret < 0 && !sleepmon_ready && !sleepmon_bound);
		} else {
			assert(!ret && sleepmon_ready);
			assert(adspsleepmon_driver_probe(&pdev) == -EBUSY);
			assert(!adspsleepmon_driver_remove(&pdev));
		}
		for (id = 1; id <= 11; id++)
			assert(!live[id]);
	}
	failure = 0;
	assert(!adspsleepmon_driver_probe(&pdev) && sleepmon_generation == 2);
	assert(me->lpm_wait_time == 5 && me->lpi_wait_time == 15 &&
	       !me->b_panic_lpm && !me->b_panic_lpi && !me->b_config_adsp_ssr_enable);
	memory[3][0] = (2u << 28) | (36u << 16);
	for (i = 0; i < 4; i++) {
		smem_bad = i;
		short_smem = -1;
		assert(sleepmon_rpmsg_probe(&rp) == -ENOENT);
		smem_bad = -1;
		short_smem = i;
		assert(sleepmon_rpmsg_probe(&rp) == -EINVAL);
		assert(!me->smem_init_done && !me->rpmsgdev && !me->lpm_stats);
	}
	short_smem = -1;
	assert(!sleepmon_rpmsg_probe(&rp) && me->smem_init_done && !populated);
	assert(sleepmon_rpmsg_probe(&duplicate) == -EBUSY && populated == 1);
	me->adsp_version = 2;
	for (queried = 0; queried < 4; queried++) {
		sleepmon_get_dsppm_clients();
		assert(!me->reply);
		sleepmon_finish_reply(NULL);
	}
	assert(printed == 1);
	sleepmon_rpmsg_remove(&rp);
	assert(!me->rpmsgdev && !me->adsp_version);
	assert(!adspsleepmon_driver_remove(&pdev));
	for (id = 1; id <= 11; id++)
		assert(!live[id]);
	puts("PASS: SysMon sizes, SMEM publication, probe unwind and DSPPM reply lifetime");
	return 0;
}
