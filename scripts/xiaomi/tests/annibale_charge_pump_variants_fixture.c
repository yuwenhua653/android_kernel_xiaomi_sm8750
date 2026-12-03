/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
#define mca_log_info(...) ((void)0)
enum { MCA_EVENT_TYPE_CP_INFO, MCA_EVENT_CP_IIC_ERROR, MCA_CP_TYPE_PARALLEL = 1 };
struct i2c_client { int id, failures, attempts; };
struct sc8581_device { struct i2c_client *client; int chip_vendor; };
struct mca_quick_charge_info {
	int cp_type, cp_chip_vendor;
	struct { int cur_work_cp, cur_cp_mode; } proc_data;
};
static int bus_events, backoffs, steps, fail_at, settle_result;
static int cp_read_byte(struct i2c_client *bus, u8 reg, u8 *out)
{
	assert(reg == 0x6e);
	if (++bus->attempts <= bus->failures)
		return -ENXIO;
	*out = (u8)bus->id;
	return 0;
}
static void msleep(unsigned int ms)
{
	assert(ms == 100);
	backoffs++;
}
static void mca_event_block_notify(int type, int event, void *arg)
{
	assert(type == MCA_EVENT_TYPE_CP_INFO && event == MCA_EVENT_CP_IIC_ERROR && !arg);
	bus_events++;
}
static int platform_class_cp_enable_adc(int role, bool enable)
{
	assert(steps++ == 0 && role == CP_ROLE_MASTER && enable);
	return fail_at == steps ? -EIO : 0;
}
static int platform_class_cp_set_mode(int role, int mode)
{
	assert(steps == (role == CP_ROLE_MASTER ? 1 : 2) && mode == 1);
	steps++;
	return fail_at == steps ? -EIO : 0;
}
static int mca_quick_charge_msleep(int ms, struct mca_quick_charge_info *info)
{
	assert(ms == 20 && info->cp_chip_vendor == 5);
	assert(steps == (info->cp_type == MCA_CP_TYPE_PARALLEL ? 3 : 2));
	steps++;
	return settle_result;
}

/* PRODUCTION */

static void identity(void)
{
	struct i2c_client bus = { 0 };
	struct sc8581_device cp = { &bus, -1 };
	const int ids[] = { 0x61, 0x81, 0x85 };

	for (int i = 0; i < ARRAY_SIZE(ids); i++) {
		bus.id = ids[i];
		bus.attempts = 0;
		bus.failures = i;
		backoffs = 0;
		assert(!cp_charge_detect_device(&cp));
		assert(cp.chip_vendor == i + 1 && backoffs == i && !bus_events);
	}

	bus.id = 0x46;
	cp.chip_vendor = -1;
	bus.failures = 0;
	assert(cp_charge_detect_device(&cp) == -ENODEV);
	bus.id = 0xff;
	assert(cp_charge_detect_device(&cp) == -ENODEV);
	assert(cp.chip_vendor == -1 && !bus_events);

	bus.attempts = backoffs = 0;
	bus.failures = 5;
	assert(cp_charge_detect_device(&cp) == -ENXIO);
	assert(bus_events == 1 && bus.attempts == 5 && backoffs == 4);
}

static void prepare(void)
{
	struct mca_quick_charge_info qc = { .proc_data = { CP_ROLE_MASTER, 1 } };

	for (int parallel = 0; parallel < 2; parallel++) {
		qc.cp_type = parallel;
		for (int vendor = 1; vendor <= 5; vendor++) {
			qc.cp_chip_vendor = vendor;
			steps = fail_at = settle_result = 0;
			assert(!mca_quick_charge_prepare_cp(&qc));
			assert(steps == 2 + parallel + (vendor == 5));
		}
		for (int i = 1; i <= 2 + parallel; i++) {
			steps = 0;
			fail_at = i;
			assert(mca_quick_charge_prepare_cp(&qc) == -EIO);
			assert(steps == i);
		}
		steps = fail_at = 0;
		settle_result = -1;
		assert(mca_quick_charge_prepare_cp(&qc) == -1);
		assert(steps == 3 + parallel);
	}
}

int main(void)
{
	identity();
	prepare();
	return 0;
}
