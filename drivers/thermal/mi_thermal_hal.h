/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef MI_THERMAL_HAL_H
#define MI_THERMAL_HAL_H

/* Select the greatest available OPP not exceeding the limit supplied by the HAL. */
static inline unsigned int mi_thermal_floor(unsigned int best, unsigned int freq,
					  unsigned int limit)
{
	return freq <= limit && freq > best ? freq : best;
}

/* Sysfs input includes its byte count. Preserve a trailing newline when supplied. */
static inline int mi_thermal_store_text(char *dst, size_t capacity,
				       const char *src, size_t count)
{
	if (count >= capacity)
		return -E2BIG;
	memcpy(dst, src, count);
	dst[count] = '\0';
	return 0;
}

#endif
