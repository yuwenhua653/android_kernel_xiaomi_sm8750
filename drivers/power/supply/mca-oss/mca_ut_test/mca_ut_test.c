#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/device.h>
#include <linux/device/class.h>
#include <linux/of.h>
#include <linux/slab.h>
#include <linux/string.h>

#include <mca/common/mca_log.h>
#include <mca/common/mca_hwid.h>
#include <mca/common/mca_voter.h>
#include <mca/strategy/strategy_class.h>
#include <mca/strategy/strategy_fg_class.h>
#include <mca/platform/platform_fg_ic_ops.h>
#include <mca/platform/platform_wireless_class.h>

#ifndef MCA_LOG_TAG
#define MCA_LOG_TAG "ut_test"
#endif

#define UT_VENDOR_DEFAULT "_nvt"

struct ut_test {
	struct device *dev;
	struct class class;
};

static ssize_t current_fcc_show(const struct class *class,
				const struct class_attribute *attr, char *buf)
{
	struct mca_votable *buck;
	int wls_present = 0, quick = 0, fcc = 0;
	int type;

	platform_class_wireless_is_present(0, &wls_present);
	type = wls_present ? STRATEGY_FUNC_TYPE_QUICK_WIRELESS :
			     STRATEGY_FUNC_TYPE_QUICK_CHARGE;
	mca_strategy_func_get_status(type, STRATEGY_STATUS_TYPE_QC_CHARGE_STS, &quick);
	if (quick == 1)
		mca_strategy_func_get_status(type, STRATEGY_STATUS_TYPE_QC_IBAT_MAX, &fcc);
	else {
		buck = mca_find_votable("buck_charge_curr");
		if (buck)
			fcc = mca_get_effective_result(buck);
	}
	return sysfs_emit(buf, "%lld\n", (long long)fcc * 1000);
}
static CLASS_ATTR_RO(current_fcc);

static const char *const ut_region_suffix[] = {
	"_global",
	"_in",
	"_jp",
};
static const char *const ut_vendor_suffix[] = {
	[0] = "_byd", [1] = "_coslight", [2] = "_swd",	 [4] = "_scud",
	[5] = "_tws", [6] = "_lishen",	 [7] = "_desay",
};

static const char *ut_vendor_suffix_of(int vendor_id)
{
	if (vendor_id >= 0 &&
	    (size_t)vendor_id < ARRAY_SIZE(ut_vendor_suffix) &&
	    ut_vendor_suffix[vendor_id])
		return ut_vendor_suffix[vendor_id];

	return UT_VENDOR_DEFAULT;
}

static ssize_t config_show(const struct class *class,
			   const struct class_attribute *attr, char *buf)
{
	static const char *const fields[] = {
		"cycle_volt", "cycle_step_curr", "temp_term_curr", "thermal",
	};
	struct ut_test *ut = container_of(class, struct ut_test, class);
	struct device_node *node = ut->dev->of_node;
	const struct mca_hwid *hwid = mca_get_hwid_info();
	const char *vendor = "", *region = "", *type = "", *value;
	char devname[MCA_FG_NAME_SIZE], key[64];
	const char *name;
	int vendor_id, len = 0;
	size_t i;

	if (of_property_read_bool(node, "has-global-batt-para")) {
		if (!hwid || strategy_class_fg_get_pack_vendor_id(&vendor_id))
			return sysfs_emit(buf, "\n");
		vendor = ut_vendor_suffix_of(vendor_id);
		region = "_cn";
		if (hwid->country_version >= 1 &&
		    hwid->country_version <= ARRAY_SIZE(ut_region_suffix))
			region = ut_region_suffix[hwid->country_version - 1];
	}
	if (of_property_read_bool(node, "has-tmp-batt-para")) {
		name = platform_fg_ops_copy_device_name(0, devname, sizeof(devname));
		if (!name)
			return sysfs_emit(buf, "\n");
		if (!strcmp(name, "2@BP"))
			type = "_xm22";
		else if (!strcmp(name, "5@BP"))
			type = "_xm95";
	}
	for (i = 0; i < ARRAY_SIZE(fields); i++) {
		scnprintf(key, sizeof(key), "mi,%s%s%s%s", fields[i], vendor, region, type);
		if (!of_property_read_string(node, key, &value))
			len += sysfs_emit_at(buf, len, "%s%s,%s", i ? "," : "", fields[i], value);
	}
	scnprintf(key, sizeof(key), "mi,lossless_rechg%s%s%s", vendor, region, type);
	if (of_property_read_bool(node, key))
		len += sysfs_emit_at(buf, len, ",lossless_rechg");
	return len + sysfs_emit_at(buf, len, "\n");
}
static CLASS_ATTR_RO(config);

static struct attribute *ut_test_attrs[] = {
	&class_attr_config.attr,
	&class_attr_current_fcc.attr,
	NULL,
};
ATTRIBUTE_GROUPS(ut_test);

static int ut_test_probe(struct platform_device *pdev)
{
	struct ut_test *ut;
	int rc;

	mca_log_err("start\n");

	ut = devm_kzalloc(&pdev->dev, sizeof(*ut), GFP_KERNEL);
	if (!ut) {
		mca_log_err("memory alloc failed!\n");
		return -ENOMEM;
	}

	ut->dev = &pdev->dev;
	ut->class.name = "ut_test";
	ut->class.class_groups = ut_test_groups;

	rc = class_register(&ut->class);
	if (rc < 0) {
		mca_log_err("Failed to create ut_class, rc = %d\n", rc);
		return rc;
	}

	platform_set_drvdata(pdev, ut);
	return 0;
}

static int ut_test_remove(struct platform_device *pdev)
{
	struct ut_test *ut = platform_get_drvdata(pdev);

	class_unregister(&ut->class);
	return 0;
}

static const struct of_device_id ut_test_of_match[] = {
	{ .compatible = "charge,ut-test" },
	{},
};
MODULE_DEVICE_TABLE(of, ut_test_of_match);

static struct platform_driver ut_test_driver = {
	.driver = {
		.name = "ut_test",
		.of_match_table = ut_test_of_match,
	},
	.probe = ut_test_probe,
	.remove = ut_test_remove,
};

static int __init ut_test_init(void)
{
	int rc;

	rc = platform_driver_register(&ut_test_driver);
	if (rc < 0)
		pr_err("ut_test driver register failed!\n");

	return rc;
}
module_init(ut_test_init);

static void __exit ut_test_exit(void)
{
	platform_driver_unregister(&ut_test_driver);
}
module_exit(ut_test_exit);

MODULE_DESCRIPTION("ut test driver");
MODULE_AUTHOR("v-wangyang27@xiaomi.com");
MODULE_LICENSE("GPL v2");
