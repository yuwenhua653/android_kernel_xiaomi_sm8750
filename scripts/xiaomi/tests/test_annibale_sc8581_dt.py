# SPDX-License-Identifier: GPL-2.0-only
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ChargePumpDT(unittest.TestCase):
    def test_thresholds_gpio_defer_and_shutdown(self):
        source = (MCA / 'mca_hardware_ic/charge_pump_ic/sc8581/sc8581.c').read_text()
        functions = '\n'.join(extract(source, fn) for fn in
                              ('sc8581_parse_dt', 'sc8581_init_gpio', 'sc8581_shutdown'))
        fixture = (HERE / 'annibale_sc8581_dt_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', functions))
