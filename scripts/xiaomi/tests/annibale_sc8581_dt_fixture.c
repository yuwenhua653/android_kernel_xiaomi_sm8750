/* SPDX-License-Identifier: GPL-2.0-only */
#define EPROBE_DEFER 517
#ifndef ENODATA
#define ENODATA 61
#endif
#ifndef EOVERFLOW
#define EOVERFLOW 75
#endif
enum { SC8581_MASTER, SC8581_SLAVE, CP_MODE_DIV_MAX = 3 };
struct device_node {
	unsigned int role, length[3];
	int irq_gpio, nlpm_gpio, error[3];
};
struct device { struct device_node *of_node; };
struct sc8581_device {
	struct device *dev;
	unsigned int cp_role;
	char log_tag[4];
	int irq_gpio, nlpm_gpio;
	struct {
		unsigned int bus_ovp_th[3], usb_ovp_th[3], bus_ocp_th[3];
	} cfg;
};
struct i2c_client { struct sc8581_device *data; };
static const char *const keys[] = {
	"bus-ovp-threshold", "usb-ovp-threshold", "bus-ocp-threshold",
};
static const unsigned int thresholds[3][3] = {
	{ 20, 21, 22 }, { 30, 31, 32 }, { 40, 41, 42 },
};
static int arrays_read;
static int of_property_read_variable_u32_array(struct device_node *node, const char *name,
	unsigned int *values, unsigned int lo, unsigned int hi)
{
	unsigned int i;
	assert(lo == CP_MODE_DIV_MAX && hi == CP_MODE_DIV_MAX);
	for (i = 0; i < 3; i++) {
		if (strcmp(name, keys[i]))
			continue;
		arrays_read++;
		if (node->error[i])
			return node->error[i];
		if (node->length[i] < lo || node->length[i] > hi)
			return -EOVERFLOW;
		memcpy(values, thresholds[i], sizeof(thresholds[i]));
		return (int)node->length[i];
	}
	assert(0);
	return -EINVAL;
}
static int of_get_named_gpio(struct device_node *node, const char *name, int index)
{
	assert(!index);
	if (!strcmp(name, "cp-int"))
		return node->irq_gpio;
	assert(!strcmp(name, "cp-nlpm-gpio"));
	return node->nlpm_gpio;
}
#define gpio_is_valid(g) ((g) >= 0 && (g) < 128)
#define mca_parse_dts_u32(np, name, addr, def) \
	do { if (!strcmp(name, "ic_role")) bq->cp_role = (np)->role; } while (0)
#define strscpy(dst, src, length) memcpy(dst, src, length)
#define mca_log_info(...) ((void)0)
#define mca_log_err(...) ((void)0)
#define i2c_get_clientdata(client) ((client)->data)
static int requests, drives, adc_off, last_level, req_error;
static int request_line(int gpio)
{
	assert(gpio == 11);
	requests++;
	return req_error;
}
static int drive_line(int gpio, int level)
{
	assert(requests == 1 && !req_error && gpio == 11);
	drives++;
	last_level = level;
	return 0;
}
#define devm_gpio_request(dev, gpio, name) request_line(gpio)
#define gpio_direction_output(gpio, level) drive_line(gpio, level)
#define msleep(n) ((void)(n))
static int cp_enable_adc(struct sc8581_device *bq, bool on)
{
	assert(bq && !on);
	adc_off++;
	return 0;
}
/* PRODUCTION */
int main(void)
{
	struct device_node node = { .role = SC8581_MASTER, .length = {3, 3, 3},
		.irq_gpio = 10, .nlpm_gpio = 11 };
	struct device dev = { &node };
	struct sc8581_device bq = { .dev = &dev };
	struct i2c_client client = { &bq };
	const int errors[] = { -EINVAL, -ENODATA };
	node.irq_gpio = -EPROBE_DEFER;
	assert(sc8581_parse_dt(&bq) == -EPROBE_DEFER && !arrays_read);
	node.irq_gpio = 10;
	node.nlpm_gpio = -EPROBE_DEFER;
	assert(sc8581_parse_dt(&bq) == -EPROBE_DEFER && !arrays_read);
	node.nlpm_gpio = -ENOENT;
	assert(sc8581_parse_dt(&bq) == -ENOENT);
	node.nlpm_gpio = 11;
	for (int i = 0; i < 3; ++i) {
		for (unsigned int n = 2; n <= 4; n += 2) {
			arrays_read = 0;
			node.length[i] = n;
			assert(sc8581_parse_dt(&bq) == -EOVERFLOW && arrays_read == i + 1);
		}
		node.length[i] = 3;
		for (int j = 0; j < ARRAY_SIZE(errors); ++j) {
			arrays_read = 0;
			node.error[i] = errors[j];
			assert(sc8581_parse_dt(&bq) == errors[j] && arrays_read == i + 1);
		}
		node.error[i] = 0;
	}
	assert(!sc8581_parse_dt(&bq));
	assert(!memcmp(bq.cfg.bus_ovp_th, thresholds[0], sizeof(thresholds[0])));
	assert(!memcmp(bq.cfg.usb_ovp_th, thresholds[1], sizeof(thresholds[1])));
	assert(!memcmp(bq.cfg.bus_ocp_th, thresholds[2], sizeof(thresholds[2])));
	req_error = -EBUSY;
	assert(sc8581_init_gpio(&bq) == -EBUSY && requests == 1 && !drives);
	req_error = requests = 0;
	assert(!sc8581_init_gpio(&bq) && requests == 1 && drives == 1 && last_level == 1);
	sc8581_shutdown(&client);
	assert(drives == 2 && last_level == 0 && adc_off == 1);
	requests = drives = 0;
	node.role = SC8581_SLAVE;
	assert(!sc8581_parse_dt(&bq) && !sc8581_init_gpio(&bq));
	sc8581_shutdown(&client);
	assert(!requests && !drives && adc_off == 2);
	return 0;
}
