/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
#ifndef EOPNOTSUPP
#define EOPNOTSUPP 95
#endif
#define MCA_EVENT_NOTIFY_SIZE 64
#define BOOT_CHECK_SUCCESS 1
#define RX_CHECK_SUCCESS 2
#define TX_CHECK_SUCCESS 4
#define WIRELESS_ROLE_MASTER 0
#define msleep(ms) ((void)0)
#define mca_log_err(...) ((void)0)
enum { FIRMWARE_NO_UPDATE, FIRMWARE_UPDATING, FIRMWARE_UPDATE_ERROR, FIRMWARE_UPDATE_FINISH };
struct mca_wireless_revchg {
	struct { int firmware_update_state; bool force_download, only_check, from_bin, fw_erase; } proc_data;
};
struct mca_event_notify_data { char *event; int event_len; };
static struct mca_wireless_revchg info;
static struct mca_wireless_revchg *g_wls_rev_info = &info;
static int reads, check_error, off_count, powers, fail_power, program, confirm, fail_confirm;
static u8 result;
static void mca_event_report_uevent(struct mca_event_notify_data *e)
{ assert(e->event_len == (int)strlen(e->event)); }
static int mca_wireless_rev_charge_config(bool enable)
{
	if (!enable)
		off_count++;
	return ++powers == fail_power ? -EBUSY : 0;
}
static int platform_class_wireless_get_fw_version_check(int role, u8 *mask)
{
	reads++;
	*mask = result;
	return check_error;
}
static int platform_class_wireless_set_confirm_data(int role, u8 data)
{ assert(data == 0x66); confirm++; return fail_confirm; }
static int platform_class_wireless_download_fw(int role) { program++; return 0; }
static int platform_class_wireless_download_fw_from_bin(int role) { program++; return 0; }
static int platform_class_wireless_erase_fw(int role) { program++; return 0; }
/* PRODUCTION */
int main(void)
{
	check_error = -EIO; info.proc_data.force_download = true;
	assert(mca_wireless_rev_onekey_download_firmware() == -EIO);
	assert(!program && !confirm && off_count == 1 && reads == 1);
	assert(info.proc_data.firmware_update_state == FIRMWARE_UPDATE_ERROR);
	check_error = 0; result = 7; powers = 0; fail_power = 2;
	assert(mca_wireless_rev_onekey_download_firmware() == -EBUSY);
	assert(program == 1 && !confirm && off_count == 3);
	powers = 0; fail_power = 0; fail_confirm = -EIO;
	info.proc_data.only_check = true;
	assert(mca_wireless_rev_onekey_download_firmware() == -EIO);
	assert(program == 1 && confirm == 1 && off_count == 4);
	fail_confirm = -EOPNOTSUPP;
	assert(!mca_wireless_rev_onekey_download_firmware());
	assert(info.proc_data.firmware_update_state == FIRMWARE_UPDATE_FINISH);
	result = 3;
	assert(mca_wireless_rev_onekey_download_firmware() == -EIO);
	assert(info.proc_data.firmware_update_state == FIRMWARE_UPDATE_ERROR && confirm == 2);
	puts("wireless update policy propagates verification, power and confirmation errors");
	return 0;
}
