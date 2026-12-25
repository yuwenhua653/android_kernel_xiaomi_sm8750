# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the real reboot and PON drivers with a simulated SDAM and devres."""
from pathlib import Path
import re
import unittest

from test_annibale_r52 import compile_run

HERE = Path(__file__).resolve().parent
DRIVERS = HERE.parents[2] / 'drivers'


def driver(name):
    source = (DRIVERS / name).read_text()
    return re.sub(r'^#include .+$', '', source, flags=re.M)


class AnnibalePONLifetime(unittest.TestCase):
    def test_reboot_reason_and_sdam_fifo(self):
        fixture = (HERE / 'annibale_pon_lifetime_fixture.c').read_text()
        compile_run(fixture.replace('/* REBOOT */', driver('power/reset/qcom-reboot-reason.c'))
                    .replace('/* PON */', driver('soc/qcom/pmic-pon-log.c')))


if __name__ == '__main__':
    unittest.main()
