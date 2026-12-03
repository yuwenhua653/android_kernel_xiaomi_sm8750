/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
typedef uint32_t u32;
#ifndef ENODATA
#define ENODATA 61
#endif
#ifndef EMSGSIZE
#define EMSGSIZE 90
#endif
struct mutex { int held; };
struct device_node { int cells; bool present; u32 value; };
static void *of_find_property(struct device_node *n, const char *p, void *l)
{ return n->present ? n : NULL; }
static int of_property_count_u32_elems(struct device_node *n, const char *p)
{ return n->cells; }
static int of_property_read_u32(struct device_node *n, const char *p, u32 *v)
{ *v = n->value; return 0; }
static int kstrtouint(const char *s, int base, unsigned int *v)
{
	char *end;
	unsigned long n = strtoul(s, &end, base);
	if (end == s || (*end && strcmp(end, "\n")) || n > UINT_MAX)
		return -EINVAL;
	*v = (unsigned int)n;
	return 0;
}
#define mutex_lock(m) do { assert(!(m)->held); (m)->held = 1; } while (0)
#define mutex_unlock(m) do { assert((m)->held); (m)->held = 0; } while (0)
/* HEADER */
struct nuvolta_1652_chg { struct mca_wls_upload upload; u8 *fw_data_ptr; };
struct sc96281 { struct mca_wls_upload upload; };
static int get_calls, set_calls, program_calls, erase_calls, sc_reads, sc_writes;
static bool fail_confirm, fail_program;
static int nuvolta_1652_erase_image(struct nuvolta_1652_chg *c)
{ assert(c->upload.lock.held); erase_calls++; return 0; }
static int nuvolta_1652_get_confirm_data(struct nuvolta_1652_chg *c, u8 *v)
{ assert(c->upload.lock.held); *v = 0; get_calls++; return fail_confirm ? -EIO : 0; }
static int nuvolta_1652_set_confirm_data(struct nuvolta_1652_chg *c, int v)
{ assert(c->upload.lock.held); set_calls++; return 0; }
static u8 expected_first, expected_last;
static int nuvolta_1652_download_fw_data(struct nuvolta_1652_chg *c, u8 *image, int size)
{
	assert(c->upload.lock.held && size == MCA_WLS_FW_SIZE);
	assert(image[0] == expected_first && image[size - 1] == expected_last);
	program_calls++;
	return fail_program ? -EIO : 0;
}
static int sc96281_check_i2c(struct sc96281 *c)
{ assert(c->upload.lock.held); sc_reads++; return 0; }
static int sc96281_check_firmware_state(bool *update, void *data)
{ *update = true; return 0; }
static int mtp_program(struct sc96281 *c, bool external)
{
	assert(c->upload.lock.held);
	if (external)
		assert(c->upload.data[0] == 0x37 && c->upload.data[MCA_WLS_FW_SIZE-1] == 0xad);
	sc_writes++;
	return 0;
}
/* PRODUCTION */
int main(void)
{
	static struct nuvolta_1652_chg n;
	static struct sc96281 s;
	static u8 rows[2][MCA_WLS_FW_SIZE], bytes[MCA_WLS_FW_SIZE];
	const char *begin = "length:32768\n";
	struct device_node node = { 0 };
	u32 value = 0;
	u8 *image = rows[0];
	assert(!mca_wls_fw_property(&node, "index", 3, &value) && value == 3);
	node.present = true;
	assert(mca_wls_fw_property(&node, "index", 0, &value) == -EINVAL);
	node.cells = 2;
	assert(mca_wls_fw_property(&node, "index", 0, &value) == -EINVAL);
	node.cells = 1; node.value = 11;
	assert(!mca_wls_fw_property(&node, "index", 0, &value) && value == 11);
	assert(mca_wls_select_fw(rows, 0, 0, &image) == -ENODATA && !image);
	assert(!mca_wls_select_fw(rows, 2, 1, &image) && image == rows[1]);
	assert(mca_wls_select_fw(rows, 2, 2, &image) == -ERANGE && !image);
	assert(mca_wls_select_fw(rows, 2, UINT_MAX, &image) == -ERANGE && !image);
	assert(nuvolta_1652_download_fw(&n) == -ENODATA);
	assert(nuvolta_1652_erase_fw_data(&n) == -ENODATA && !erase_calls);
	assert(nuvolta_1652_set_fw_bin("x", 1, &n) == -ENODATA);
	assert(nuvolta_1652_set_fw_bin("length:1", 8, &n) == -EMSGSIZE);
	assert(nuvolta_1652_set_fw_bin(begin, 13, &n) == 13);
	assert(sc96281_set_fw_bin(begin, 13, &s) == 13);
	assert(sc96281_set_fw_bin("area:0", 6, &s) == 6);
	assert(sc96281_set_fw_bin("area:256", 8, &s) == -ERANGE);
	bytes[0] = 0x37; bytes[sizeof(bytes) - 1] = 0xad;
	assert(nuvolta_1652_set_fw_bin((char *)bytes, 7, &n) == 7);
	assert(sc96281_set_fw_bin((char *)bytes, 19, &s) == 19);
	assert(nuvolta_1652_download_fw_from_bin(&n) == -ENODATA && !get_calls);
	assert(sc96281_download_fw_from_bin(&s) == -ENODATA && !sc_reads);
	assert(nuvolta_1652_set_fw_bin((char *)bytes + 7, MCA_WLS_FW_SIZE-7, &n) > 0);
	assert(sc96281_set_fw_bin((char *)bytes + 19, MCA_WLS_FW_SIZE-19, &s) > 0);
	assert(nuvolta_1652_download_fw_from_bin(&n) == -ENODATA && !get_calls);
	assert(nuvolta_1652_erase_fw_data(&n) == -ENODATA && !erase_calls);
	n.fw_data_ptr = rows[0];
	expected_first = 0xc8; expected_last = 0x52;
	fail_confirm = true;
	assert(nuvolta_1652_download_fw_from_bin(&n) == -EIO && !set_calls && !program_calls);
	fail_confirm = false; fail_program = true;
	assert(nuvolta_1652_download_fw_from_bin(&n) == -EIO && program_calls == 1);
	fail_program = false;
	assert(!nuvolta_1652_download_fw_from_bin(&n) && program_calls == 2);
	assert(nuvolta_1652_download_fw_from_bin(&n) == -ENODATA && program_calls == 2);
	assert(!sc96281_download_fw_from_bin(&s) && sc_writes == 1);
	assert(sc96281_download_fw_from_bin(&s) == -ENODATA && sc_reads == 1);
	expected_first = 0x37; expected_last = 0xad; n.fw_data_ptr = bytes;
	assert(!nuvolta_1652_download_fw(&n) && program_calls == 3);
	assert(!nuvolta_1652_erase_fw_data(&n) && erase_calls == 1);
	assert(nuvolta_1652_set_fw_bin(begin, 13, &n) == 13);
	assert(nuvolta_1652_set_fw_bin((char *)bytes, MCA_WLS_FW_SIZE+1, &n) == -EMSGSIZE);
	assert(!mca_wls_upload_ready(&n.upload));
	puts("receiver firmware selection, independent partial transfers and retry checks passed");
	return 0;
}
