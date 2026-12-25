// SPDX-License-Identifier: GPL-2.0-only
/* Linux host harness. Negative errors, short buffers and independent PID/item oracles. */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/types.h>

typedef uint8_t u8;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int64_t ktime_t;
#define __packed __attribute__((packed))
#define __iomem
#define QCOM_SMEM_HOST_ANY UINT32_MAX
#define DEFINE_MUTEX(x) struct mutex x = { PTHREAD_MUTEX_INITIALIZER }
#define ARRAY_SIZE(x) (sizeof(x) / sizeof((x)[0]))
#define EXPORT_SYMBOL_GPL(x)
#define IS_ERR(x) ((uintptr_t)(x) >= (uintptr_t)-4095)
#define PTR_ERR(x) ((intptr_t)(x))
#define check_add_overflow __builtin_add_overflow
#define memcpy_fromio memcpy
#define kcalloc(n, sz, flags) (fail_alloc ? NULL : calloc(n, sz))
#define kfree free
#define pr_err(...)
#define __arch_counter_get_cntvct() 100ULL
#define ktime_get_boottime() 100LL
#define udelay(n) abort()
#define platform_get_drvdata(pdev) ((pdev)->data)
#define device_destroy(...)
#define class_destroy(...)
#define cdev_del(...)
#define unregister_chrdev_region(...)
#define debugfs_remove_recursive(...)
struct cdev { int dummy; };
struct file { void *private_data; };
struct platform_device { struct stats_drvdata *data; };
struct mutex { pthread_mutex_t lock; };
#define mutex_lock(m) assert(!pthread_mutex_lock(&(m)->lock))
#define mutex_unlock(m) assert(!pthread_mutex_unlock(&(m)->lock))
#define lockdep_assert_held(m) assert(pthread_mutex_trylock(&(m)->lock) == EBUSY)

/* TYPES */

static bool fail_alloc, pause_reader;
static int smem_error, qmp_error, syncs, sends, puts_seen;
static u32 items, host;
static size_t trim;
static struct sleep_stats smem;
static struct llc_island_stats_active_scids llc;
static pthread_barrier_t gate;
static u32 regs[256];
static struct sleep_stats rpm[3];
static struct stats_data records[3];
static struct stats_config cfg;
static struct stats_drvdata provider = {
	.lock = { PTHREAD_MUTEX_INITIALIZER }, .qmp = (void *)1,
	.config = &cfg, .d = records, .base = regs,
};
static struct file handle = { .private_data = &provider };

static void *qcom_smem_get(u32 pid, u32 item, size_t *size)
{
	lockdep_assert_held(&sleep_stats_mutex);
	assert(size);
	if (smem_error)
		return (void *)(intptr_t)smem_error;
	host = pid;
	items = item;
	if (item == 661) {
		assert(pid == 2);
		*size = sizeof(llc) - trim;
		return &llc;
	}
	*size = sizeof(smem) - trim;
	return &smem;
}

static int qmp_send(void *qmp, const char *text, size_t n)
{
	assert(qmp == provider.qmp && n == 64 && !puts_seen);
	assert(strstr(text, "drvs_ddr_votes") || strstr(text, "cx_vote"));
	lockdep_assert_held(&sleep_stats_mutex);
	lockdep_assert_held(&provider.lock);
	++sends;
	if (pause_reader) {
		pthread_barrier_wait(&gate);
		pthread_barrier_wait(&gate);
	}
	return qmp_error;
}

static void qmp_put(void *qmp)
{
	assert(!published_stats && qmp == provider.qmp);
	assert(!pthread_mutex_trylock(&provider.lock.lock));
	mutex_unlock(&provider.lock);
	++puts_seen;
}

static u32 readl_relaxed(void *addr)
{
	u32 value;

	memcpy(&value, addr, sizeof(value));
	return value;
}

static u64 readq_relaxed(void *addr)
{
	u64 value;

	memcpy(&value, addr, sizeof(value));
	return value;
}

static int qcom_stats_ddr_freq_sync(int *modes, struct sleep_stats *data)
{
	++syncs;
	assert(*modes == 20);
	*modes = 1;
	data->count = 55;
	return 0;
}

static int qcom_stats_copy_to_user(unsigned long arg, struct sleep_stats *data, size_t size)
{
	assert(size == sizeof(*data));
	memcpy((void *)arg, data, size);
	return 0;
}

static struct sleep_stats *a_system_stats, *b_system_stats;
struct seq_file { void *private; int lines; };
#define strim(text) ((void)(text))
#define pr_warn(...)
static void seq_printf(struct seq_file *s, const char *fmt, ...)
{
	++s->lines;
}
#define seq_puts seq_printf

/* PRODUCTION */

static void check_pm_and_debugfs(void)
{
	struct sleep_stats after[3] = { 0 };
	u32 *base = regs + cfg.ddr_stats_offset / 4;
	struct seq_file seq = { .private = base };
	bool debug_aoss = true;

	a_system_stats = after;
	b_system_stats = rpm;
	after[1].count = rpm[1].count;
	assert(!has_system_slept(&debug_aoss) && !debug_aoss);
	after[0].count = rpm[0].count;
	after[1].count = 0;
	assert(!has_system_slept(&debug_aoss) && debug_aoss);
	assert(!has_system_slept(NULL));
	after[0].count = 0;
	assert(has_system_slept(&debug_aoss) && !debug_aoss);
	a_system_stats = b_system_stats = NULL;

	base[1] = 21;
	assert(ddr_stats_show(&seq, NULL) == -EIO && !seq.lines);
	base[1] = 3;
	assert(ddr_stats_show(&seq, NULL) == -EIO && !seq.lines);
	base[1] = 5;
	assert(ddr_stats_show(&seq, NULL) == -EIO && !seq.lines);
	base[1] = 4;
	base[4] = 10;
	assert(!ddr_stats_show(&seq, NULL) && seq.lines == 4);
	base[1] = 0;
}

static void check_routes(void)
{
	static const struct {
		const char *name;
		u32 pid, item;
	} want[] = {
		{ "apss", UINT32_MAX, 631 }, { "modem", 1, 605 }, { "wpss", 13, 605 },
		{ "adsp", 2, 606 }, { "adsp_island", 2, 613 }, { "cdsp", 5, 607 },
		{ "slpi", 3, 608 }, { "gpu", 0, 609 }, { "display", 0, 610 },
		{ "slpi_island", 3, 613 }, { "aosd" }, { "cxsd" }, { "ddr" },
	};
	struct qcom_sleep_snapshot snapshot = { 0 };
	struct sleep_stats out;
	unsigned long arg = (unsigned long)&out;
	unsigned int i;

	assert(qcom_stats_read_sleep("apss", &snapshot) == -ENODEV);
	assert(qcom_stats_device_ioctl(&handle, APSS_IOCTL, arg) == -ENODEV);
	drv = published_stats = &provider;
	cfg = rpmh_v4_data;
	for (i = 0; i < 3; i++) {
		rpm[i].count = 10 + i;
		memcpy(&rpm[i].stat_type, want[10 + i].name, 4);
		records[i].base = &rpm[i];
	}
	for (i = 0; i < ARRAY_SIZE(want); i++) {
		unsigned int cmd = _IOR(0x9d, i, struct sleep_stats *);

		smem.count = i;
		assert(!strcmp(qcom_stats_ioctl_name(cmd), want[i].name));
		assert(!qcom_stats_device_ioctl(&handle, cmd, arg));
		assert(out.count == i);
		if (i < 10)
			assert(items == want[i].item && host == want[i].pid);
		items = 0;
		assert(!qcom_stats_read_sleep(want[i].name, &snapshot));
		assert(snapshot.count == i);
		if (i < 10)
			assert(items == want[i].item && host == want[i].pid);
	}
	cfg.num_records = 2;
	assert(qcom_stats_device_ioctl(&handle, DDR_IOCTL, arg) == -ENODEV);
	assert(qcom_stats_device_ioctl(&handle, 123, arg) == -EINVAL);
	assert(!syncs);
	cfg = rpmh_v4_data;
	assert(!qcom_stats_device_ioctl(&handle, DDR_STATS_IOCTL, arg));
	assert(syncs == 1 && out.count == 55);
	handle.private_data = NULL;
	assert(qcom_stats_device_ioctl(&handle, GPU_IOCTL, arg) == -ENODEV);
	handle.private_data = &provider;
	fail_alloc = true;
	assert(qcom_stats_device_ioctl(&handle, GPU_IOCTL, arg) == -ENOMEM);
	fail_alloc = false;
	assert(qcom_stats_read_sleep(NULL, &snapshot) == -EINVAL);
	assert(qcom_stats_read_sleep("apss", NULL) == -EINVAL);
	assert(qcom_stats_read_sleep("adsp2", &snapshot) == -EINVAL);
	cfg.subsystem_stats_in_smem = false;
	assert(qcom_stats_read_sleep("adsp", &snapshot) == -EOPNOTSUPP);
	cfg = rpmh_v4_data;
	trim = 1;
	assert(qcom_stats_read_sleep("adsp", &snapshot) == -EIO);
	trim = 0;
	smem_error = -ENOENT;
	assert(qcom_stats_read_sleep("adsp", &snapshot) == -ENOENT);
	smem_error = 0;
	smem.last_entered_at = 90;
	smem.accumulated = 10;
	assert(!qcom_stats_read_sleep("adsp", &snapshot));
	assert(snapshot.accumulated == 20 && smem.accumulated == 10);
	smem.accumulated = UINT64_MAX;
	assert(qcom_stats_read_sleep("adsp", &snapshot) == -EOVERFLOW);
	smem.last_entered_at = 101;
	assert(qcom_stats_read_sleep("adsp", &snapshot) == -EAGAIN);
	assert(snapshot.accumulated == 20);
}

static void check_votes(void)
{
	struct qcom_stats_cx_vote_info legacy[28], full[29];
	struct ddr_stats_ss_vote_info ddr[28];
	struct llc_island_stats_active_scids copy = { 0 };
	struct ddr_freq_residency freq[1] = { 0 };
	u32 *base = regs + cfg.ddr_stats_offset / 4;
	u32 *vote = base + 2;
	unsigned int i;

	assert(!sends);
	for (i = 0; i < 29; i++)
		((u8 *)vote)[i] = i + 1;
	assert(!cx_stats_get_ss_vote_info(28, legacy));
	assert(!cx_stats_get_ss_vote_info(29, full));
	for (i = 0; i < 28; i++)
		assert(legacy[i].level == i + 1 && full[i].level == i + 1);
	assert(full[28].level == 29);
	cfg.read_cx_final_vote = false;
	assert(cx_stats_get_ss_vote_info(29, full) == -EINVAL);
	assert(cx_stats_get_ss_vote_info(27, full) == -EINVAL);
	assert(ddr_stats_get_ss_vote_info(27, ddr) < 0);
	assert(sends == 2);
	cfg = rpmh_v4_data;
	vote[0] = DRV_ABSENT;
	vote[1] = DRV_INVALID;
	vote[27] = (12 << 14) | 81;
	assert(!ddr_stats_get_ss_vote_info(28, ddr));
	assert(ddr[0].ab == DRV_ABSENT && ddr[1].ib == DRV_INVALID);
	assert(ddr[27].ab == 12 && ddr[27].ib == 81);
	qmp_error = -ETIMEDOUT;
	assert(cx_stats_get_ss_vote_info(29, full) == -ETIMEDOUT);
	assert(ddr_stats_get_ss_vote_info(28, ddr) == -ETIMEDOUT);
	qmp_error = 0;
	base[1] = 21;
	assert(cx_stats_get_ss_vote_info(29, full) == -EINVAL);
	assert(ddr_stats_get_ss_vote_info(28, ddr) == -EINVAL);
	assert(!ddr_stats_get_residency(1, freq));
	base[1] = 2;
	vote[0] = vote[4] = (400 << 16) | 0x100;
	vote[1] = vote[5] = 10;
	assert(!ddr_stats_get_residency(0, freq) && freq->freq == 0);
	assert(ddr_stats_get_residency(1, freq) == 1 && freq->freq == 400);
	base[1] = 0;
	llc.scid_count[63] = 42;
	assert(!llc_stats_get_active_scids(&copy) && copy.scid_count[63] == 42);
	llc.scid_count[63] = 76;
	assert(!llc_stats_get_active_scids(&copy) && copy.scid_count[63] == 76);
	trim = 1;
	assert(llc_stats_get_active_scids(&copy) == -EIO);
	trim = 0;
	smem_error = -ENOENT;
	assert(llc_stats_get_active_scids(&copy) == -ENOENT);
	smem_error = 0;
}

static void *read_during_remove(void *unused)
{
	struct qcom_stats_cx_vote_info votes[29];

	assert(!cx_stats_get_ss_vote_info(29, votes));
	return NULL;
}

static void *unbind(void *unused)
{
	struct platform_device pdev = { .data = &provider };

	lockdep_assert_held(&sleep_stats_mutex);
	pthread_barrier_wait(&gate);
	assert(!qcom_stats_remove(&pdev));
	return NULL;
}

int main(void)
{
	pthread_t reader, remover;
	struct qcom_sleep_snapshot out;
	struct qcom_stats_cx_vote_info votes[29];
	struct ddr_stats_ss_vote_info ddr[28];

	check_routes();
	check_pm_and_debugfs();
	check_votes();
	pause_reader = true;
	assert(!pthread_barrier_init(&gate, NULL, 2));
	assert(!pthread_create(&reader, NULL, read_during_remove, NULL));
	pthread_barrier_wait(&gate);
	assert(!pthread_create(&remover, NULL, unbind, NULL));
	assert(!pthread_join(reader, NULL) && !pthread_join(remover, NULL));
	assert(!pthread_barrier_destroy(&gate));
	assert(puts_seen == 1 && !published_stats);
	assert(qcom_stats_read_sleep("apss", &out) == -ENODEV);
	assert(cx_stats_get_ss_vote_info(29, votes) == -ENODEV);
	assert(ddr_stats_get_ss_vote_info(28, ddr) == -ENODEV);
	assert(llc_stats_get_active_scids(&llc) == -ENODEV);
	assert(qcom_stats_device_ioctl(&handle, DDR_STATS_IOCTL, 0) == -ENODEV);
	return 0;
}
