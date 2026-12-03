/* SPDX-License-Identifier: GPL-2.0-only */
#define container_of(ptr, type, member) ((type *)((char *)(ptr) - offsetof(type, member)))
#define scnprintf snprintf
#define UT_VENDOR_DEFAULT "_nvt"
#define MCA_FG_NAME_SIZE 64
#define STRATEGY_FUNC_TYPE_QUICK_CHARGE 1
#define STRATEGY_FUNC_TYPE_QUICK_WIRELESS 3
#define STRATEGY_STATUS_TYPE_QC_CHARGE_STS 2
#define STRATEGY_STATUS_TYPE_QC_IBAT_MAX 5
struct class { int dummy; };
struct class_attribute { int dummy; };
struct device_node { const char *key, *value, *flag; bool regional, temp; };
struct device { struct device_node *of_node; };
struct ut_test { struct device *dev; struct class class; };
struct mca_hwid { unsigned int country_version; };
struct mca_votable { int result; };
static struct mca_hwid hwid;
static struct mca_votable buck = { 3500 };
static int vendor, vendor_error, wls, quick, fcc;
static const char *gauge_name;

static int sysfs_emit_at(char *buf, int pos, const char *fmt, ...)
{
	va_list args;
	int n;
	assert(pos >= 0 && pos < PAGE_SIZE);
	va_start(args, fmt);
	n = vsnprintf(buf + pos, PAGE_SIZE - (size_t)pos, fmt, args);
	va_end(args);
	return min(n, PAGE_SIZE - 1 - pos);
}
#define sysfs_emit(buf, ...) sysfs_emit_at(buf, 0, __VA_ARGS__)
static bool of_property_read_bool(struct device_node *node, const char *key)
{
	if (!strcmp(key, "has-global-batt-para")) return node->regional;
	if (!strcmp(key, "has-tmp-batt-para")) return node->temp;
	return node->flag && !strcmp(key, node->flag);
}
static int of_property_read_string(struct device_node *node, const char *key, const char **out)
{
	if (!node->key || strcmp(key, node->key)) return -EINVAL;
	*out = node->value;
	return 0;
}
static const struct mca_hwid *mca_get_hwid_info(void) { return &hwid; }
static int strategy_class_fg_get_pack_vendor_id(int *id) { *id = vendor; return vendor_error; }
static const char *platform_fg_ops_copy_device_name(int role, char *buf, size_t size)
{ return gauge_name; }
static int platform_class_wireless_is_present(int role, int *present)
{ *present = wls; return 0; }
static int mca_strategy_func_get_status(int type, int status, int *out)
{
	assert(type == (wls ? STRATEGY_FUNC_TYPE_QUICK_WIRELESS : STRATEGY_FUNC_TYPE_QUICK_CHARGE));
	if (status == 2) *out = quick;
	else { assert(status == 5); *out = fcc; }
	return 0;
}
static struct mca_votable *mca_find_votable(const char *name)
{ assert(!strcmp(name, "buck_charge_curr")); return &buck; }
static int mca_get_effective_result(struct mca_votable *v) { return v->result; }

/* PRODUCTION */

int main(void)
{
	struct device_node node = { .key = "mi,cycle_volt_nvt_cn", .value = "4400",
				    .flag = "mi,lossless_rechg_nvt_cn", .regional = true };
	struct device dev = { &node };
	struct ut_test ut = { .dev = &dev };
	char buf[PAGE_SIZE + 1], big[PAGE_SIZE * 2];
	vendor = 3;
	assert(config_show(&ut.class, NULL, buf) == (int)strlen("cycle_volt,4400,lossless_rechg\n"));
	assert(!strcmp(buf, "cycle_volt,4400,lossless_rechg\n"));
	hwid.country_version = 1; vendor = 2;
	node.key = "mi,cycle_volt_swd_global";
	config_show(&ut.class, NULL, buf);
	assert(!strcmp(buf, "cycle_volt,4400\n"));
	gauge_name = "2@BP"; node.temp = true; node.key = "mi,cycle_volt_swd_global_xm22";
	config_show(&ut.class, NULL, buf);
	assert(!strcmp(buf, "cycle_volt,4400\n"));
	node.temp = false; node.key = NULL;
	assert(config_show(&ut.class, NULL, buf) == 1 && !strcmp(buf, "\n"));
	vendor_error = -1;
	assert(config_show(&ut.class, NULL, buf) == 1 && !strcmp(buf, "\n"));
	vendor_error = 0; node.regional = false; node.key = "mi,thermal";
	memset(big, '1', sizeof(big) - 1); big[sizeof(big) - 1] = 0;
	node.value = big; buf[PAGE_SIZE] = '!';
	assert(config_show(&ut.class, NULL, buf) == PAGE_SIZE - 1);
	assert(buf[PAGE_SIZE] == '!' && !buf[PAGE_SIZE - 1]);
	for (wls = 0; wls < 2; wls++) {
		quick = 0; current_fcc_show(&ut.class, NULL, buf);
		assert(!strcmp(buf, "3500000\n"));
		quick = 1; fcc = 17600; current_fcc_show(&ut.class, NULL, buf);
		assert(!strcmp(buf, "17600000\n"));
	}
	return 0;
}
