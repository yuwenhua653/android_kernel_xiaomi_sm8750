# SPDX-License-Identifier: GPL-2.0-only
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ChipIoTests(unittest.TestCase):
    def test_masked_updates_probe_failures_and_retries(self):
        chips = MCA / 'mca_hardware_ic'
        cp = (chips / 'charge_pump_ic/sc8581/sc8581.c').read_text()
        ls = (chips / 'load_switch_ic/sc7601/sc7601.c').read_text()
        functions = [extract(cp, name) for name in
                     ('cp_update_bits', 'sc8581_init_device', 'sc8581_set_operation_mode',
                      'sc8581_get_fsw', 'sc8581_get_tdie')]
        functions.extend(extract(ls, name) for name in
                         ('ls_update_bits', 'sc760x_set_lowpower_mode', 'sc7601_init_device'))
        fixture = (HERE / 'annibale_mca_chip_io_fixture.c').read_text()
        regs = (chips / 'charge_pump_ic/sc8581/inc/sc8581_reg.h').read_text()
        compile_run(BASE + regs + fixture.replace('/* PRODUCTION */', '\n'.join(functions)))


if __name__ == '__main__':
    unittest.main()
