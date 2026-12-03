# SPDX-License-Identifier: GPL-2.0-only
import re
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ChargePumpVariants(unittest.TestCase):
    def test_chip_identity_and_charge_start(self):
        cp = MCA / 'mca_hardware_ic/charge_pump_ic/sc8581'
        driver = (cp / 'sc8581.c').read_text()
        header = (cp / 'inc/sc8581.h').read_text()
        regs = (cp / 'inc/sc8581_reg.h').read_text()
        platform = (MCA / 'include/mca/platform/platform_cp_class.h').read_text()
        strategy = (MCA / 'mca_strategy/strategy_charger/mca_strategy_quickchg.c').read_text()
        types = [re.search(r'enum ' + name + r' \{.*?\n\};', text, re.S).group()
                 for name, text in (('mca_cp_vendor', platform), ('cp_model', header),
                                    ('mca_cp_role', platform))]
        constants = [re.search(r'^#define ' + name + r' .*', text, re.M).group()
                     for name, text in (('SY6541_ADC_SETTLE_MS', strategy),
                                        ('ERROR_RECOVERY_COUNT', header))]
        functions = [extract(driver, 'cp_charge_detect_device'),
                     extract(strategy, 'mca_quick_charge_prepare_cp')]
        fixture = (HERE / 'annibale_charge_pump_variants_fixture.c').read_text()
        compile_run('\n'.join([BASE, regs, *types, *constants,
                               fixture.replace('/* PRODUCTION */', '\n'.join(functions))]))
