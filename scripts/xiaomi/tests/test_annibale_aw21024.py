# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract


class AW21024Tests(unittest.TestCase):
    def test_io_failures_and_brightness_conversion(self):
        driver = (Path(__file__).resolve().parents[3] /
                  'drivers/leds/leds-aw21024.c').read_text()
        code = '\n'.join(extract(driver, name) for name in (
            'aw21024_i2c_write_bits', 'aw21024_scale_brightness',
            'aw21024_chip_enable', 'aw21024_pwm_set', 'aw21024_apse_set',
            'aw21024_led_init'))
        fixture = Path(__file__).with_name('annibale_aw21024_fixture.c').read_text()
        compile_run(fixture.replace('/* PRODUCTION */', code))
