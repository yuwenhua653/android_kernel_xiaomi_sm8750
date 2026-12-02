/* SPDX-License-Identifier: GPL-2.0-only */
typedef uint8_t u8;
typedef uint32_t u32;
#define VOUT_REG 2
#define VOUT_REG_BASE 2850
#define VOUT_REG_MAX 5500
#define VOUT_REG_STEP 50
#define VOUT_THRSHOLD_DEFAULT 3400
#define mca_log_err(...) ((void)0)
#define mca_log_debug(...) ((void)0)
struct device_node { bool normal, hbm; int cells, error; u32 value; };
struct device { struct device_node *of_node; };
struct boost_bypass_dev {
	struct device *dev; int *client; test_lock io_lock;
	bool suport_hbm; u32 vout_threshold, hbm_vout_threshold;
};
static void *of_find_property(struct device_node *n,const char *p,void *unused)
{ return (!strcmp(p,"vout_threshold") ? n->normal : n->hbm) ? n : NULL; }
static int of_property_count_u32_elems(struct device_node *n,const char *p) { return n->cells; }
static bool of_property_read_bool(struct device_node *n,const char *p) { return n->hbm; }
static int of_property_read_u32(struct device_node *n,const char *p,u32 *v)
{ *v=n->value; return n->error; }
static int writes, reads, write_result, read_result, code;
static int i2c_smbus_write_byte_data(int *client,int reg,u8 value)
{ assert(reg==2 && mutex_depth==1); writes++; code=value; return write_result; }
static int i2c_smbus_read_byte_data(int *client,int reg)
{ assert(reg==2 && mutex_depth==1); reads++; return read_result; }
/* PRODUCTION */
int main(void)
{
	struct device_node n = { 0 };
	struct device dev = { NULL };
	struct boost_bypass_dev b = { &dev, NULL, TEST_LOCK_INIT, false, 0, 0 };
	assert(hl7603_parse_dt(&b) == -EINVAL);
	dev.of_node = &n;
	assert(!hl7603_parse_dt(&b) && b.vout_threshold == 3400 && !b.suport_hbm);
	n.normal = true; n.cells = 2; assert(hl7603_parse_dt(&b) == -EINVAL);
	n.cells = 1; n.error = -EINVAL; assert(hl7603_parse_dt(&b) == -EINVAL);
	n.error = 0; n.value = 6000; assert(hl7603_parse_dt(&b) == -ERANGE);
	n.value = 3450; assert(!hl7603_parse_dt(&b) && b.vout_threshold == 3450);
	assert(hl7603_set_voltage_threshold(&b, 1) == -ERANGE && !writes);
	write_result = -EIO; assert(hl7603_set_voltage_threshold(&b,3450) == -EIO && !reads);
	write_result = 0; read_result = -EIO;
	assert(hl7603_set_voltage_threshold(&b,3450) == -EIO && reads == 1);
	read_result = 12; assert(!hl7603_set_voltage_threshold(&b,3450) && code == 12);
	assert(mutex_depth == 0);
	return 0;
}
