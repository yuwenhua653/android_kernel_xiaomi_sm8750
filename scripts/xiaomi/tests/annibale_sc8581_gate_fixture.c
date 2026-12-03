/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
#define mca_log_info(...) ((void)0)
#define mca_log_err(...) ((void)0)
#define BITS_PER_LONG ((int)(sizeof(unsigned long) * CHAR_BIT))
#define BIT(n) (1UL << (n))
#define msleep(ms) ((void)0)
struct i2c_client {
	u8 data[256];
	unsigned int reads, writes, judgments;
	int faulty_block, block_result, write_error, read_error;
	bool stuck;
};
struct sc8581_device {
	struct i2c_client *client;
	test_lock ovpgate_lock;
	unsigned long ovpgate_blockers;
	bool ovpgate_en, ovpgate_verified, i2c_is_working;
};
union cp_propval { int dummy; };

static int i2c_smbus_read_i2c_block_data(struct i2c_client *client, u8 reg, int len, u8 *buf)
{
	int ret = (++client->reads == (unsigned int)client->faulty_block) ? client->block_result : len;

	assert(mutex_depth == 1);
	if (ret >= 0)
		memcpy(buf, &client->data[reg], (size_t)ret);
	return ret;
}

static int cp_update_bits(struct i2c_client *client, u8 reg, u8 mask, u8 value)
{
	assert(mutex_depth == 1 && reg == SC8581_REG_0B);
	client->writes++;
	if (!client->write_error && !client->stuck)
		client->data[reg] = (client->data[reg] & ~mask) | (value & mask);
	return client->write_error;
}

static int cp_read_byte(struct i2c_client *client, u8 reg, u8 *value)
{
	assert(mutex_depth == 1 && reg == SC8581_REG_0B);
	if (!client->read_error)
		*value = client->data[reg];
	return client->read_error;
}

static void sc8581_abnormal_charging_judge(struct sc8581_device *cp, u8 *data)
{
	struct i2c_client *client = cp->client;

	assert(mutex_depth == 0);
	assert(!memcmp(data, &client->data[1], SC8581_REG_0B - 1));
	assert(data[INT_STAT_REG] == client->data[0x10]);
	assert(data[INT_FLAG_REG] == client->data[0x11]);
	assert(data[FLT_FLAG_REG] == client->data[0x13]);
	assert(data[DEVICE_ID_REG] == client->data[0x6e]);
	assert(data[FAULT_STATUS_REG] == client->data[0x70]);
	client->judgments++;
}

/* PRODUCTION */

static void test_snapshot(void)
{
	struct i2c_client client = { 0 };
	struct sc8581_device cp = { .client = &client, .ovpgate_lock = TEST_LOCK_INIT,
				    .ovpgate_en = true, .i2c_is_working = true };
	int length[] = { 16, 16, 4 };

	for (int i = 0; i < 256; i++)
		client.data[i] = (u8)i;
	client.data[SC8581_REG_0A] &= ~SC8581_CP_SWITCHING_STAT_MASK;
	client.data[SC8581_REG_0B] &= ~SC8581_OVPGATE_EN_MASK;
	for (int i = 1; i <= 3; i++) {
		client.faulty_block = i;
		for (int size = -1; size < length[i - 1]; size++) {
			client.reads = 0;
			client.block_result = size < 0 ? -ENXIO : size;
			assert(sc8581_dump_important_regs(&cp, NULL) == (size < 0 ? -ENXIO : -EIO));
			assert(client.reads == (unsigned int)i && client.writes == 0);
			assert(client.judgments == 0 && mutex_depth == 0);
		}
	}
	client.reads = 0;
	client.faulty_block = 0;
	assert(!sc8581_dump_important_regs(&cp, NULL));
	assert(client.reads == 3 && client.writes == 1 && client.judgments == 1);
	assert(cp.ovpgate_verified && (client.data[SC8581_REG_0B] & SC8581_OVPGATE_EN_MASK));
	client.data[SC8581_REG_0A] |= SC8581_CP_SWITCHING_STAT_MASK;
	assert(!sc8581_dump_important_regs(&cp, NULL));
	assert(client.writes == 1 && client.judgments == 1);
}

static void test_votes(void)
{
	struct i2c_client bus[2] = { 0 };
	struct sc8581_device master = { .client = &bus[0], .ovpgate_lock = TEST_LOCK_INIT,
					.ovpgate_en = true, .i2c_is_working = true };
	struct sc8581_device slave = { .client = &bus[1], .ovpgate_lock = TEST_LOCK_INIT,
				       .ovpgate_en = true, .i2c_is_working = true };

	assert(ops_cp_enable_ovpgate_with_check(-1, false, &master) == -EINVAL);
	assert(ops_cp_enable_ovpgate_with_check(BITS_PER_LONG, false, &master) == -EINVAL);
	assert(!bus[0].writes);
	assert(!ops_cp_enable_ovpgate_with_check(2, false, &master));
	assert(!ops_cp_enable_ovpgate_with_check(3, false, &master));
	assert(!ops_cp_enable_ovpgate_with_check(2, false, &slave));
	assert(bus[0].writes == 1 && bus[1].writes == 1);
	assert(!ops_cp_enable_ovpgate_with_check(2, true, &master));
	assert(bus[0].writes == 1 && master.ovpgate_blockers == BIT(3));
	bus[0].stuck = true;
	assert(ops_cp_enable_ovpgate_with_check(3, true, &master) == -EIO);
	assert(bus[0].writes == 1 + MCA_SET_OVPGATE_COUNT);
	assert(!master.ovpgate_en && !master.ovpgate_verified && master.ovpgate_blockers == BIT(3));
	bus[0].stuck = false;
	bus[0].write_error = -ENXIO;
	assert(ops_cp_enable_ovpgate_with_check(3, true, &master) == -ENXIO);
	bus[0].write_error = 0;
	bus[0].read_error = -ENXIO;
	assert(ops_cp_enable_ovpgate_with_check(3, true, &master) == -ENXIO);
	assert(!master.ovpgate_verified && master.ovpgate_blockers == BIT(3));
	bus[0].read_error = 0;
	assert(!ops_cp_enable_ovpgate_with_check(3, false, &master));
	assert(!(bus[0].data[SC8581_REG_0B] & SC8581_OVPGATE_EN_MASK));
	assert(!ops_cp_enable_ovpgate_with_check(3, true, &master));
	assert(master.ovpgate_en && master.ovpgate_verified && !master.ovpgate_blockers);
	assert(!sc8581_restore_gate_config(&slave));
	assert(slave.ovpgate_verified && !(bus[1].data[SC8581_REG_0B] & SC8581_OVPGATE_EN_MASK));
	assert(bus[1].data[SC8581_REG_0B] & SC8581_WPCGATE_EN_MASK);
	bus[1].stuck = true;
	bus[1].data[SC8581_REG_0B] = SC8581_OVPGATE_EN_MASK;
	assert(sc8581_restore_gate_config(&slave) == -EIO && !slave.ovpgate_verified);
	assert(!slave.ovpgate_en && slave.ovpgate_blockers == BIT(2));
	assert(!sc8581_enable_ovpgate(&master, false));
	assert(!ops_cp_enable_ovpgate_with_check(2, true, &master));
	assert(master.ovpgate_en && mutex_depth == 0);
}

int main(void)
{
	test_snapshot();
	test_votes();
	return 0;
}
