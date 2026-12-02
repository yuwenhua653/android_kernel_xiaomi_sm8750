/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint32_t u32;
typedef int64_t s64;
typedef s64 ktime_t;
#define U16_MAX UINT16_MAX
#define SUBPMIC_QC_VOLT_MIN 4500
#define SUBPMIC_QC_VOLT_MAX 12000
enum { SUBPMIC_PROP_BUS_VOLT, SUBPMIC_PROP_QC_VOLT, SUBPMIC_PROP_CHARGE_CURRENT,
	PD_PROP_SELECT_PPS_PDO, PD_PROP_PPS_MAX_POWER };
enum { XM_CHARGER_TYPE_HVDCP2, XM_CHARGER_TYPE_HVDCP3P5 };
struct qcom_subpmic { int real_type, online; };
static ktime_t clock_ms;
#define ktime_get_boottime() clock_ms
#define ktime_ms_delta(a, b) ((a) - (b))
#define msleep(ms) ((void)(clock_ms += (ms)))
#define mca_log_err(...) ((void)0)
#define mca_log_info(...) ((void)0)
static int reads, writes, fail_read, fail_write, last_id;
static u32 written;
static int mca_adsp_glink_read_prop(int id, void *out, size_t n)
{
	assert(n == sizeof(u32));
	if (++reads == fail_read)
		return -EIO;
	assert(id == PD_PROP_PPS_MAX_POWER || id == SUBPMIC_PROP_BUS_VOLT);
	*(u32 *)out = id == PD_PROP_PPS_MAX_POWER ? 87 : 5000000;
	return 0;
}
static int mca_adsp_glink_write_prop(int id, const void *in, size_t n)
{
	assert(n == sizeof(written));
	last_id = id;
	memcpy(&written, in, n);
	return ++writes == fail_write ? -EIO : 0;
}
/* PRODUCTION */
int main(void)
{
	struct qcom_subpmic sc = { XM_CHARGER_TYPE_HVDCP3P5, 1 };
	unsigned int value = 0;
	assert(!adsp_pd_protocol_get_pps_max_power(&value, NULL));
	assert(value == 87 && reads == 1 && writes == 0);
	assert(adsp_pd_protocol_select_pps_pdo(-1, 3000, NULL) == -EINVAL);
	assert(adsp_pd_protocol_select_pps_pdo(9000, INT_MAX, NULL) == -EINVAL);
	assert(!writes);
	assert(!adsp_pd_protocol_select_pps_pdo(9000, 3000, NULL));
	assert(last_id == PD_PROP_SELECT_PPS_PDO && written == ((450U << 16) | 60U));
	fail_write = writes + 1;
	assert(qcom_subpmic_set_charge_current(NULL, 1100) == -EIO);
	assert(last_id == SUBPMIC_PROP_CHARGE_CURRENT && written == 1100);
	reads = writes = 0; fail_read = 1;
	assert(qcom_subpmic_set_qc_volt(&sc, 9000) == -EIO && !writes);
	reads = writes = 0; fail_read = 0; fail_write = 1;
	assert(qcom_subpmic_set_qc_volt(&sc, 9000) == -EIO && reads == 1);
	reads = writes = 0; fail_read = 2; fail_write = 0;
	assert(qcom_subpmic_set_qc_volt(&sc, 9000) == -EIO && writes == 1);
	return 0;
}
