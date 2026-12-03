# SPDX-License-Identifier: GPL-2.0-only
import unittest
from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ChargeTelemetry(unittest.TestCase):
    def test_region_properties_and_current(self):
        source = (MCA / 'mca_ut_test/mca_ut_test.c').read_text()
        selectors = source[source.index('static const char *const ut_region_suffix'):
                           source.index('static ssize_t config_show')]
        functions = (selectors + extract(source, 'config_show') + '\n' +
                     extract(source, 'current_fcc_show'))
        fixture = (HERE / 'annibale_ut_test_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', functions))
