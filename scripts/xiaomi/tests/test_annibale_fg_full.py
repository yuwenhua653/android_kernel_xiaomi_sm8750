# SPDX-License-Identifier: GPL-2.0-only
"""Exercise dispatch and teardown of the full MCA fuel-gauge provider."""
from pathlib import Path
import re
import unittest
from test_annibale_r52 import BASE, MCA, compile_run, extract


class FullFuelGaugeTests(unittest.TestCase):
    def test_unregister_and_snapshot(self):
        header = (MCA / 'include/mca/platform/platform_fg_ic_ops.h').read_text(encoding='utf-8')
        source = (MCA / 'mca_platform/mca_platform_fg_ic_ops.c').read_text(encoding='utf-8')
        source = source[:source.index('static struct platform_driver')]
        production = re.sub(r'^#include .*$', '', header + '\n' + source, flags=re.M)
        fixture = Path(__file__).with_name('annibale_fg_full_fixture.c').read_text(encoding='utf-8')
        compile_run(BASE + fixture.replace('/* PRODUCTION */', production))

    def test_gauge_frame_and_name(self):
        bq = (MCA / 'mca_hardware_ic/fuelgauge_ic/bq27z561/bq27z561.c').read_text(encoding='utf-8')
        code = '\n'.join(extract(bq, f) for f in ['checksum', 'fg_mac_unpack',
                                                  'fg_set_fake_device_name'])
        fixture = Path(__file__).with_name('annibale_bq_frame_fixture.c').read_text(encoding='utf-8')
        compile_run(BASE + fixture.replace('/* PRODUCTION */', code))


if __name__ == '__main__':
    unittest.main()
