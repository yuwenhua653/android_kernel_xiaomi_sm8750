/* SPDX-License-Identifier: GPL-2.0-only */
#include <assert.h>
#include <errno.h>
#include <limits.h>
#include <stdbool.h>
#include <stdint.h>

typedef uint8_t u8;
typedef uint64_t u64;
#define min(a, b) ((a) < (b) ? (a) : (b))
#define div_u64(a, b) ((a) / (b))
#define usleep_range(a, b) ((void)0)
#define AW21024_REG_GCR 0x00
#define AW21024_REG_GCCR 0x6e
#define AW21024_BIT_CHIP_EN_CLOSE_MASK (~1U)
#define AW21024_BIT_CHIP_EN 1
#define AW21024_BIT_CHIP_CLOSE 0
#define AW21024_BIT_CLKPRQ_MASK (~0x70U)
#define AW21024_CLKPRQ_31KH 7
#define AW21024_BIT_APSE_MASK (~0x80U)
#define AW21024_BIT_APSE_ENABLE 0x80
#define AW21024_BIT_APSE_DISABLE 0

struct aw21024 {
    unsigned int clk_pwm, dts_led_current, conversion_led_current;
    bool apse_mode;
    struct { unsigned int max_brightness; } cdev;
    unsigned char reg[256];
    unsigned int transfers, fail;
};

static int aw21024_i2c_read(struct aw21024 *led, unsigned char reg, unsigned char *data)
{
    if (++led->transfers == led->fail)
        return -5;
    *data = led->reg[reg];
    return *data;
}

static int aw21024_i2c_write(struct aw21024 *led, unsigned char reg, unsigned char value)
{
    if (++led->transfers == led->fail)
        return -5;
    led->reg[reg] = value;
    return 0;
}

/* PRODUCTION */

int main(void)
{
    struct aw21024 led = { 0 };
    unsigned int i;

    assert(aw21024_scale_brightness(42, 255) == 42);
    assert(aw21024_scale_brightness(4, 1023) == 1);
    assert(aw21024_scale_brightness(512, 1023) == 127);
    assert(aw21024_scale_brightness(8, 2047) == 1);
    assert(aw21024_scale_brightness(UINT_MAX, UINT_MAX) == 255);
    assert(aw21024_scale_brightness(1, 0) == 0);
    led.clk_pwm = 3;
    led.apse_mode = true;
    led.dts_led_current = 512;
    led.cdev.max_brightness = 1023;
    for (i = 1; i <= 7; ++i) {
        led.transfers = 0;
        led.fail = i;
        assert(aw21024_led_init(&led) == -5);
        assert(led.transfers == i);
    }
    led.fail = 0;
    led.reg[AW21024_REG_GCR] = 0x08;
    assert(aw21024_led_init(&led) == 0);
    assert(led.reg[AW21024_REG_GCR] == 0xb9);
    assert(led.reg[AW21024_REG_GCCR] == 127);
    led.transfers = 0;
    assert(aw21024_pwm_set(&led, 8) == -EINVAL && !led.transfers);
    return 0;
}
