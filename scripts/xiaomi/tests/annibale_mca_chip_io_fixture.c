/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
struct sc8581_device;
struct i2c_client { u8 regs[256]; struct sc8581_device *cp; };
#define i2c_get_clientdata(client) ((client)->cp)
struct sc7601_device { struct i2c_client *client; int bat_ovp, limit_chg_curr, pre_chg_curr, vfc_chg_volt; };
struct sc8581_device {
	struct i2c_client *client;
	int operation_mode, work_mode, chip_vendor;
	struct { int min, step; } fsw_cfg;
	test_lock io_lock;
};
#define mca_log_info(...) ((void)0)
#define mca_log_err(...) ((void)0)
#define ERROR_RECOVERY_COUNT 3
#define SC7601_REG_01 1
#define SC7601_REG_02 2
#define SC7601_REG_03 3
#define SC7601_REG_04 4
#define SC7601_REG_06 6
#define SC7601_REG_08 8
#define SC7601_REG04_EN_MASK 0x80
#define SC7601_LOWPOWER_MASK 0x40
enum { CP_MODE_DIV4, CP_MODE_DIV2, CP_MODE_DIV1 };
enum { SC8561, SC8581, SC8585 };
static int fail_at, transfers, writes, protects, protection_error;
static int config_failures, attempts, reset_error;
static int cp_read_byte(struct i2c_client *client, u8 reg, u8 *value) {
	if (++transfers == fail_at) return -EIO;
	*value = client->regs[reg]; return 0;
}
static int cp_write_byte(struct i2c_client *client, u8 reg, u8 value) {
	writes++;
	if (++transfers == fail_at) return -EIO;
	client->regs[reg] = value; return 0;
}
static int ls_read_byte(struct sc7601_device *sc, u8 reg, u8 *value) {
	return cp_read_byte(sc->client, reg, value);
}
static int ls_write_byte(struct sc7601_device *sc, u8 reg, u8 value) {
	return cp_write_byte(sc->client, reg, value);
}
static int sc8581_set_reg_reset(struct sc8581_device *cp) { (void)cp; return reset_error; }
static int sc8581_enable_parallel_func(struct sc8581_device *cp, bool v) { (void)cp; assert(!v); return 0; }
static int sc8581_configure_device(struct sc8581_device *cp) {
	(void)cp; return ++attempts <= config_failures ? -EIO : 0;
}
static int sc8581_init_protection(struct sc8581_device *cp, int mode) {
	(void)cp; assert(mode == CP_MODE_DIV2); protects++; return protection_error;
}
/* PRODUCTION */
int main(void) {
	struct i2c_client client = { 0 };
	struct sc8581_device cp = { &client, -1, -1, SC8581, { SC8581_FSW_MIN, SC8581_FSW_STEP }, TEST_LOCK_INIT };
	struct sc7601_device sc = { &client, 5500, 7000, 100, 3100 };
	int i, steps, reading;

	client.cp = &cp;
	fail_at = 1;
	assert(cp_update_bits(&client, 1, 0xf0, 0x50) == -EIO && !writes && transfers == 1);
	transfers = 0; fail_at = 2;
	assert(cp_update_bits(&client, 1, 0xf0, 0x50) == -EIO && writes == 1 && !client.regs[1]);
	transfers = 0; fail_at = 0; client.regs[1] = 0xa9;
	assert(!cp_update_bits(&client, 1, 0xf0, 0x56) && client.regs[1] == 0x59);
	transfers = writes = 0; fail_at = 1;
	assert(ls_update_bits(&sc, 1, 0x0f, 0x22) == -EIO && !writes && transfers == 1);
	assert(client.regs[1] == 0x59);

	transfers = writes = 0; fail_at = 0;
	memset(client.regs, 0xaa, sizeof(client.regs));
	assert(!sc7601_init_device(&sc));
	assert(client.regs[1] == 139 && client.regs[2] == 0x0b && client.regs[3] == 0x90);
	assert(client.regs[4] == 0xea && client.regs[6] == 0x16 && client.regs[8] == 0xfa);
	steps = transfers;
	for (i = 1; i <= steps; i++) {
		memset(client.regs, 0xaa, sizeof(client.regs));
		fail_at = i; transfers = writes = 0;
		assert(sc7601_init_device(&sc) == -EIO && transfers == i);
	}

	transfers = writes = 0; fail_at = 0; protection_error = -EAGAIN;
	assert(sc8581_set_operation_mode(&cp, SC8581_FORWARD_2_1_CHARGER_MODE) == -EAGAIN);
	assert(!transfers && !writes && cp.work_mode == -1 && cp.operation_mode == -1);
	protection_error = 0; fail_at = 2;
	assert(sc8581_set_operation_mode(&cp, SC8581_FORWARD_2_1_CHARGER_MODE) == -EIO);
	assert(cp.work_mode == -1 && cp.operation_mode == -1);
	fail_at = 0;
	assert(!sc8581_set_operation_mode(&cp, SC8581_FORWARD_2_1_CHARGER_MODE));
	assert(protects == 3 && cp.work_mode == CP_MODE_DIV2 &&
	       cp.operation_mode == SC8581_FORWARD_2_1_CHARGER_MODE);
	reset_error = -ENODEV;
	assert(sc8581_init_device(&cp) == -ENODEV && !attempts);
	reset_error = 0; config_failures = 1;
	assert(!sc8581_init_device(&cp) && attempts == 2);
	attempts = 0; config_failures = 9;
	assert(sc8581_init_device(&cp) == -EIO && attempts == ERROR_RECOVERY_COUNT);

	client.regs[SC8581_REG_0C] = 0x8f;
	transfers = 0; fail_at = 1; reading = -1;
	assert(sc8581_get_fsw(&cp, &reading) == -EIO && reading == -1);
	fail_at = 0;
	assert(!sc8581_get_fsw(&cp, &reading) && reading == 725);
	transfers = 0;
	assert(!sc8581_get_tdie(&cp, &reading) && !reading && !transfers);
	cp.chip_vendor = SC8585;
	cp.fsw_cfg.min = SC8585_FSW_MIN; cp.fsw_cfg.step = SC8585_FSW_STEP;
	assert(!sc8581_get_fsw(&cp, &reading) && reading == 240);
	for (i = 1; i <= 2; i++) {
		fail_at = i; transfers = 0; reading = -1;
		assert(sc8581_get_tdie(&cp, &reading) == -EIO && reading == -1);
		assert(transfers == i);
	}
	fail_at = 0;
	client.regs[SC8581_REG_27] = 0xfe; client.regs[SC8581_REG_28] = 0x12;
	assert(!sc8581_get_tdie(&cp, &reading) && reading == 0x12 * 5);
	client.regs[SC8581_REG_27] = 0xff;
	assert(!sc8581_get_tdie(&cp, &reading) && reading == 0x112 * 5);
	puts("PASS: masked register updates, initialization, mode, retries, frequency and die temperature reads");
	return 0;
}
