/* SPDX-License-Identifier: GPL-2.0-only */
#include <sys/types.h>
/* ENUMS */
/* HELPERS */
struct device;
struct device_attribute { int unused; };
static int calls, event_temp;
static char board[128];
static int kstrtoint(const char *str, unsigned int base, int *value)
{
	char *end;
	long v = strtol(str, &end, base);
	if (end == str || (*end && strcmp(end, "\n")))
		return -EINVAL;
	*value = v;
	return 0;
}
static void mca_event_block_notify(unsigned int type, unsigned long event, void *data)
{
	assert(type == MCA_EVENT_TYPE_THERMAL_TEMP);
	assert(event == MCA_EVENT_THERMAL_BOARD_TEMP_CHANGE);
	event_temp = *(int *)data;
	calls++;
}
static ssize_t text_store(struct device *dev, struct device_attribute *attr,
			  const char *buf, size_t count)
{
	int ret = mi_thermal_store_text(board, sizeof(board), buf, count);
	return ret < 0 ? ret : (ssize_t)count;
}
/* CALLBACK */
int main(void)
{
	char field[8] = "ok";
	unsigned int i, best = 0;
	const unsigned int table[] = { 2000000, 1600000, 3000000, 1000000, 1600000 };
	assert(!mi_thermal_store_text(field, sizeof(field), "%x%p\n", 5));
	assert(!strcmp(field, "%x%p\n"));
	assert(mi_thermal_store_text(field, sizeof(field), "12345678", 8) == -E2BIG);
	assert(!strcmp(field, "%x%p\n"));
	for (i = 0; i < ARRAY_SIZE(table); i++)
		best = mi_thermal_floor(best, table[i], 1900000);
	assert(best == 1600000);
	assert(mi_thermal_floor(0, 1000000, 999999) == 0);
	assert(board_temp_store(NULL, NULL, "31400\n", 6) == 6);
	assert(calls == 1 && event_temp == 31400 && !strcmp(board, "31400\n"));
	assert(board_temp_store(NULL, NULL, "junk", 4) == -EINVAL);
	assert(calls == 1);
	return 0;
}
