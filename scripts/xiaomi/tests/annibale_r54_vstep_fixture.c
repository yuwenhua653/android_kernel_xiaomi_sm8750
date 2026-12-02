/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#define mca_log_err(...) ((void)0)
#define mca_log_debug(...) ((void)0)
#define MCA_QUICK_CHG_DEFAULT_VSTEP 20
#define HARDWARE_PROJECT_P11 11
#ifndef max
#define max(a,b) ((a) > (b) ? (a) : (b))
#endif
typedef uint32_t u32;
typedef int64_t s64;

/* BINDING */

struct device_node {
	bool generation, anti_present, ex, table;
	int count, anti, scalar_cells;
	const char *strings[85];
};
struct device { struct device_node *of_node; };
struct mca_hwid { u32 platform_version; };
struct mca_quick_charge_info {
	struct device *dev;
	struct { int cur_stage[1], ratio; } proc_data;
	struct mca_quick_charge_volt_step_para vstep_para[VSTEP_PARA_MAX_GROUP];
	bool vstep_cycle_profile, anti_overvoltage_strategy;
	u32 drop_fv_cycle, drop_fv_value;
};
static struct device_node dt;
static struct device dev = { &dt };
static struct mca_hwid hwid = { HARDWARE_PROJECT_P11 };
static int cycle_value, gauge_error, reads;

static const struct mca_hwid *mca_get_hwid_info(void) { return &hwid; }
static int strategy_class_fg_ops_get_cyclecount(int *cycles)
{
	reads++;
	*cycles = cycle_value;
	return gauge_error;
}
static const void *of_find_property(const struct device_node *n, const char *p, int *len)
{
	(void)len;
	if (!strcmp(p, "vstep_para")) return n->table ? n : NULL;
	if (!strcmp(p, "effective-on-p-generation")) return n->generation ? n : NULL;
	if (!strcmp(p, "anti-overvoltage-strategy")) return n->anti_present ? n : NULL;
	if (!strcmp(p, "enable-vstep-ex")) return n->ex ? n : NULL;
	return NULL;
}
static bool of_property_read_bool(const struct device_node *n, const char *p)
{ return of_find_property(n, p, NULL) != NULL; }
static int of_property_count_u32_elems(const struct device_node *n, const char *p)
{ (void)p; return n->scalar_cells; }
static int of_property_read_u32(const struct device_node *n, const char *p, u32 *x)
{ (void)p; *x = (u32)n->anti; return 0; }
static int of_property_count_strings(const struct device_node *n, const char *p)
{ (void)p; return n->count; }
static int of_property_read_string_index(const struct device_node *n, const char *p,
					 int i, const char **v)
{
	(void)p;
	if (i < 0 || i >= n->count) return -EINVAL;
	*v = n->strings[i];
	return 0;
}
static int kstrtoint(const char *s, int base, int *value)
{
	char *end;
	long v;
	errno = 0;
	v = strtol(s, &end, base);
	if (end == s || *end || errno || v < INT_MIN || v > INT_MAX) return -EINVAL;
	*value = (int)v;
	return 0;
}

/* PRODUCTION */

/* Public annibale-charger-common.dtsi at efb44ba29a0a. */
static const int board[][5] = {
	{1,300,2000,0,2}, {2,300,2000,0,4}, {4,300,8000,20,20},
	{4,300,4000,20,17}, {4,300,2000,10,8}, {4,300,1200,10,5},
	{4,300,600,0,2}, {1,800,2000,0,2}, {2,800,2000,0,4},
	{4,800,8000,0,10}, {4,800,6000,0,5}, {4,800,4000,0,2}
};
static int parse(struct mca_quick_charge_info *info)
{
	memset(info, 0, sizeof(*info));
	info->dev = &dev;
	return mca_quick_charge_parse_vstep_para(info);
}

int main(void)
{
	struct mca_quick_charge_info info;
	char numbers[60][16];
	int r, c;
	dt.table = dt.generation = dt.anti_present = true;
	dt.scalar_cells = dt.anti = 1;
	dt.count = 60;
	for (r = 0; r < 12; r++) {
		for (c = 0; c < 5; c++) {
			int i = r * 5 + c;
			snprintf(numbers[i], sizeof(numbers[i]), "%d", board[r][c]);
			dt.strings[i] = numbers[i];
		}
	}
	assert(parse(&info) == 0 && info.vstep_cycle_profile && info.anti_overvoltage_strategy);
	for (r = 0; r < 12; r++) {
		const struct mca_quick_charge_volt_step_para *row = &info.vstep_para[r];
		assert(row->volt_ratio == board[r][0] && row->cycle_count == board[r][1]);
		assert(row->cur_gap == board[r][2] && row->vbat_gap == board[r][3]);
		assert(row->vstep_ratio == board[r][4]);
		cycle_value = r < 7 ? 299 : 301;
		info.proc_data.ratio = row->volt_ratio;
		assert(mca_quick_charge_get_vstep(&info, -row->cur_gap, 4000, 4200, 4500) ==
		       20 * row->vstep_ratio);
	}
	info.proc_data.ratio = 4;
	cycle_value = 299;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4100, 4120, 4200) == 400);
	assert(mca_quick_charge_get_vstep(&info, 8000, 4100, 4119, 4200) == 160);
	assert(mca_quick_charge_get_vstep(&info, 7999, 4100, 4120, 4200) == 340);
	assert(mca_quick_charge_get_vstep(&info, 8000, 4101, 4120, 4200) == 20);
	cycle_value = 300;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4120, 4200, 4050) == 400);
	assert(mca_quick_charge_get_vstep(&info, 8000, 4121, 4200, 4050) == 20);
	cycle_value = 301;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4120, 4200, 4050) == 200);
	cycle_value = 799;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4120, 4200, 4050) == 200);
	cycle_value = 800;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4000, 4200, 4500) == 20);
	cycle_value = -1;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4000, 4200, 4500) == 20);
	cycle_value = 301;
	gauge_error = -1;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4000, 4200, 4500) == 20);
	gauge_error = 0;
	dt.anti_present = false;
	assert(parse(&info) == 0 && info.vstep_cycle_profile && !info.anti_overvoltage_strategy);
	info.proc_data.ratio = 4;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4000, 4200, 4500) == 400);
	info.proc_data.cur_stage[0] = 1;
	assert(mca_quick_charge_get_vstep(&info, 8000, 4000, 4200, 4500) == 20);
	assert(mca_quick_charge_get_vstep(&info, -8000, 4000, 4200, 4500) == 400);
	dt.anti_present = true;
	dt.anti = 2;
	assert(parse(&info) == -EINVAL);
	dt.anti = 1;
	dt.scalar_cells = 0;
	assert(parse(&info) == -EINVAL);
	dt.scalar_cells = 1;
	dt.count = 59;
	assert(parse(&info) == -EINVAL);
	dt.count = 85;
	assert(parse(&info) == -EINVAL);
	dt.count = 60;
	dt.strings[59] = "oops";
	assert(parse(&info) == -EINVAL);
	dt.strings[59] = "2147483647";
	assert(parse(&info) == -EINVAL);
	dt.strings[59] = "2";
	dt.ex = true;
	assert(parse(&info) == -EOPNOTSUPP);
	dt.ex = false;
	dt.table = false;
	assert(parse(&info) == -EINVAL);
	dt.anti_present = dt.generation = false;
	assert(parse(&info) == 0 && !info.vstep_cycle_profile);
	dt.table = true;
	assert(parse(&info) == -EINVAL);
	dt.count = 3;
	dt.strings[0] = "4"; dt.strings[1] = "600"; dt.strings[2] = "2";
	assert(parse(&info) == 0 && !info.vstep_cycle_profile);
	info.proc_data.ratio = 4;
	gauge_error = -1;
	reads = 0;
	assert(mca_quick_charge_get_vstep(&info, 600, 0, 0, 0) == 40 && !reads);
	assert(mca_quick_charge_get_vstep(&info, 599, 0, 0, 0) == 20 && !reads);
	dt.strings[2] = "0";
	dt.count = 6;
	dt.strings[3] = dt.strings[4] = dt.strings[5] = "0";
	assert(parse(&info) == 0);
	info.proc_data.ratio = 4;
	assert(mca_quick_charge_get_vstep(&info, 600, 0, 0, 0) == 20 && !reads);
	puts("P11 five-column selectors, all 12 rows, outer cutoffs and legacy profiles passed");
	return 0;
}
