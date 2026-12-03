// SPDX-License-Identifier: GPL-2.0-only
#ifndef _MCA_WIRELESS_FW_H_
#define _MCA_WIRELESS_FW_H_

#include <linux/errno.h>
#include <linux/kstrtox.h>
#include <linux/mutex.h>
#include <linux/of.h>
#include <linux/string.h>

#define MCA_WLS_FW_SIZE 32768

struct mca_wls_upload {
	struct mutex lock;
	u8 data[MCA_WLS_FW_SIZE];
	unsigned int received;
	bool started;
};

static inline int mca_wls_fw_property(struct device_node *node, const char *name,
				     u32 fallback, u32 *value)
{
	if (!of_find_property(node, name, NULL)) {
		*value = fallback;
		return 0;
	}
	if (of_property_count_u32_elems(node, name) != 1)
		return -EINVAL;
	return of_property_read_u32(node, name, value);
}

static inline int mca_wls_select_fw(u8 images[][MCA_WLS_FW_SIZE], size_t rows,
				   u32 index, u8 **image)
{
	*image = NULL;
	if (!rows)
		return -ENODATA;
	if (index >= rows)
		return -ERANGE;
	*image = images[index];
	return 0;
}

static inline bool mca_wls_upload_ready(const struct mca_wls_upload *upload)
{
	return upload->started && upload->received == sizeof(upload->data);
}

/* The caller holds upload->lock across staging and across each download. */
static inline int mca_wls_stage_fw(struct mca_wls_upload *upload, const char *buf,
				   int count, bool invert)
{
	char number[16];
	unsigned int value;
	int prefix = 0, i;

	if (!buf || count <= 0)
		return -EINVAL;
	if (count >= 7 && !memcmp(buf, "length:", 7)) {
		prefix = 7;
		upload->started = false;
		upload->received = 0;
	} else if (count >= 5 && !memcmp(buf, "area:", 5)) {
		prefix = 5;
	}
	if (prefix) {
		int n = count - prefix;

		if (!n || n >= (int)sizeof(number) || memchr(buf + prefix, 0, n))
			return -EINVAL;
		memcpy(number, buf + prefix, n);
		number[n] = 0;
		if (kstrtouint(number, 10, &value))
			return -EINVAL;
		if (prefix == 7) {
			if (value != sizeof(upload->data))
				return -EMSGSIZE;
			upload->started = true;
		} else if (value > 255) {
			return -ERANGE;
		}
		return count;
	}
	if (!upload->started)
		return -ENODATA;
	if ((unsigned int)count > sizeof(upload->data) - upload->received) {
		upload->started = false;
		return -EMSGSIZE;
	}
	if (invert) {
		for (i = 0; i < count; i++)
			upload->data[upload->received + i] = ~(u8)buf[i];
	} else {
		memcpy(upload->data + upload->received, buf, count);
	}
	upload->received += count;
	return count;
}

#endif
