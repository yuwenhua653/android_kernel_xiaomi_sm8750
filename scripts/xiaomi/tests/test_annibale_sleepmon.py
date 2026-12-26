# SPDX-License-Identifier: GPL-2.0-only
"""Build the driver's parser, SMEM publication, lifecycle and reply handling on the host."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract

HERE = Path(__file__).resolve().parent


class TestSleepmon(unittest.TestCase):
    def test_rollback_and_data(self):
        src = (HERE.parents[2] / 'drivers/soc/qcom/adsp_sleepmon.c').read_text()
        fixture = (HERE / 'annibale_sleepmon_fixture.c').read_text()
        functions = ('sleepmon_find_events', 'sleepmon_smem', 'adspsleepmon_smem_init',
                     'sleepmon_finish_reply', 'sleepmon_get_dsppm_clients',
                     'sleepmon_rpmsg_probe', 'sleepmon_rpmsg_remove',
                     'sleepmon_put_remote', 'sleepmon_start',
                     'adspsleepmon_driver_probe', 'adspsleepmon_driver_remove')
        self.assertNotIn('wait_for_completion(', src)
        self.assertIn('.owner = THIS_MODULE,', src)
        compile_run(fixture.replace('/* IMPLEMENTATION */', '\n'.join(extract(src, f)
                                                                     for f in functions)))
