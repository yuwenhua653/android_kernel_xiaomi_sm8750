/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
typedef int8_t s8;
typedef uint32_t u32;
#ifndef ENODEV
#define ENODEV 19
#endif
#define NFG1000_STATUS_CMD 0x3f
#define NFG1000_READ_REG 0x31
#define NFG1000_WRITE_REG 0x30
#define NFG1000_SECTION_SIZE 512
#define NFG1000_PAGE_SIZE 128
#define I2C_M_RD 1
#define usleep_range(a,b) ((void)0)
#define msleep(a) ((void)0)
#define mca_log_err(...) ((void)0)
#define mutex_lock(l) ((void)0)
#define mutex_unlock(l) ((void)0)
struct i2c_msg { int addr, flags, len; u8 *buf; };
struct client { int addr, adapter; };
struct bq_fg_chip { struct client *client; int support_nvt1000_ota; };
static int transfers, transfer_ret, writes, fail_write, judges, auth_calls, erase_calls;
static bool fail_erase;
static int i2c_transfer(int ad, struct i2c_msg *msg, int n)
{
	transfers++;
	if (n == 2 && msg[1].len == 3) {
		const u8 ok[] = {1, 0x55, 0x48};
		memcpy(msg[1].buf, ok, 3);
	}
	return transfer_ret;
}
static int nfg1000_write(struct bq_fg_chip *bq, u8 reg, u8 *buf, u8 len)
{ return ++writes == fail_write ? -EIO : 1; }
static int nfg1000_erase_flash_step(struct bq_fg_chip *bq, u32 addr, u8 count)
{ erase_calls++; return fail_erase ? -EIO : 0; }
static int nfg1000_update_judge(struct bq_fg_chip *bq) { judges++; return 0; }
static int nfg1000_ota_program_step2_ShaAuth(struct bq_fg_chip *bq) { auth_calls++; return 0; }
static int nfg1000_mcu_auth_ok(struct bq_fg_chip *bq) { return 0; }
static int nfg1000_ota_program_step4_gauge_version(struct bq_fg_chip *bq) { return 0; }
static int nfg1000_ota_program_step5_update_gauge(struct bq_fg_chip *bq) { return 0; }
static int nfg1000_ota_program_step6_CheckCrc(struct bq_fg_chip *bq) { return 0; }
static int nfg1000_ota_program_step7_ExitBoot(struct bq_fg_chip *bq) { return 0; }
/* PRODUCTION */
int main(void)
{
	struct client client = { 0, 1 };
	struct bq_fg_chip bq = { &client, 0 };
	u8 data[NFG1000_SECTION_SIZE] = { 0 };
	int i;
	assert(GetCRC8((u8 *)"123456789", 9) == 0xf4);
	assert(!nfg1000_ota_update_check(&bq) && !judges && !writes && !transfers);
	bq.support_nvt1000_ota = 1; fail_write = 1;
	assert(nfg1000_ota_update_check(&bq) == -EIO && judges == 1 && writes == 1);
	for (i = 1; i <= 5; i++) {
		fail_write = i; writes = transfers = 0;
		assert(nfg1000_update_APP(&bq) == -EIO);
		assert(writes == i && !transfers && !auth_calls);
	}
	fail_write = 0; transfer_ret = 1;
	assert(nfg1000_update_APP(&bq) == -EIO && !auth_calls);
	assert(nfg1000_read_flash_step(&bq, 0, data, sizeof(data)) < 0);
	transfer_ret = 2;
	assert(!nfg1000_update_APP(&bq) && auth_calls == 1);
	fail_erase = true; writes = 0;
	assert(nfg1000_update_flash_step(&bq, 0, data) == -EIO && !writes);
	fail_erase = false;
	for (i = 1; i <= 8; i++) {
		writes = transfers = 0; fail_write = i;
		assert(nfg1000_update_flash_step(&bq, 0, data) == -EIO);
		assert(writes == i && !transfers);
	}
	puts("gauge OTA opt-in, I2C completion, boot status and page failures passed");
	return 0;
}
