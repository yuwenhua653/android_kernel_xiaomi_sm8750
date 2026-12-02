# SPDX-License-Identifier: GPL-2.0-only
"""Check fingerprint screen events against the real notifier client bodies."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract


class FingerprintPanelTests(unittest.TestCase):
    def test_registration_retry_and_detach(self):
        here = Path(__file__).resolve().parent
        source = (here.parents[2] / 'drivers/input/fingerprint/mi_fp/fp_driver.c').read_text()
        names = ('fp_screen_state_for_fingerprint_callback', 'fp_subscribe_panel',
                 'fp_register_panel_notifier_work', 'fp_stop_panel_notifier')
        body = '\n'.join(extract(source, name) for name in names)
        fixture = (here / 'annibale_fp_panel_fixture.c').read_text()
        compile_run(fixture.replace('/* PRODUCTION */', body))
