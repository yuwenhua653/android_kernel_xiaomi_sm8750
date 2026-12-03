# SPDX-License-Identifier: GPL-2.0-only
import re
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ChargePumpGate(unittest.TestCase):
    def test_snapshot_and_gate_faults(self):
        path = MCA / 'mca_hardware_ic/charge_pump_ic/sc8581'
        source = (path / 'sc8581.c').read_text()
        regs = (path / 'inc/sc8581_reg.h').read_text()
        indices = re.search(r'enum cp_reg_idx \{.*?\n\};', source, re.S).group()
        constants = '\n'.join(re.findall(r'^#define (?:CP_DUMP_REG_LEN|MCA_SET_OVPGATE_COUNT) .*',
                                        source, re.M))
        functions = '\n'.join(extract(source, fn) for fn in (
            'cp_read_i2c_block_data', 'sc8581_set_ovpgate_locked', 'sc8581_enable_ovpgate',
            'sc8581_restore_gate_config', 'sc8581_dump_important_regs', 'ops_cp_enable_ovpgate_with_check'))
        fixture = (HERE / 'annibale_sc8581_gate_fixture.c').read_text()
        compile_run(BASE + regs + indices + '\n' + constants + '\n' +
                    fixture.replace('/* PRODUCTION */', functions))
