/* SPDX-License-Identifier: GPL-2.0-only */
typedef unsigned char u8;
typedef unsigned short u16;
#define REG_BLOCK_LENGTH 32
struct bq_fg_chip { char fake_device_name[8]; };
/* PRODUCTION */

int main(void)
{
	u8 frame[36] = { 0x10, 0, 9, 7, 5, 3 };
	u8 data[4] = { 0 };
	struct bq_fg_chip bq = { { 0 } };

	frame[35] = 8;
	frame[34] = checksum(frame, 6);
	assert(!fg_mac_unpack(frame, data, sizeof(data)));
	assert(data[0] == 9 && data[3] == 3);
	frame[35] = 0;
	assert(fg_mac_unpack(frame, data, sizeof(data)) == -EIO);
	assert(!fg_set_fake_device_name(&bq, "gauge-A\n", 8));
	assert(!strcmp(bq.fake_device_name, "gauge-A"));
	assert(fg_set_fake_device_name(&bq, "too-long", 8) == -E2BIG);
	assert(!strcmp(bq.fake_device_name, "gauge-A"));
	return 0;
}
