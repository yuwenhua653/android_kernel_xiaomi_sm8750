# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the DMOF worker, transaction and lifecycle paths without SCMI hardware."""
import os
from pathlib import Path
import unittest

from test_annibale_ipc_lifetime import driver
from test_annibale_r52 import compile_run


class TestDmof(unittest.TestCase):
    @unittest.skipUnless(os.name == 'posix', 'Host threads use pthreads')
    def test_dmof_lifecycle(self):
        source = driver('soc/qcom/qti_dmof_scmi.c')
        self.assertIn('.remove_new = qcom_dmof_remove', source)
        fixture = Path(__file__).with_name('annibale_dmof_fixture.c').read_text()
        compile_run(fixture.replace('/* DRIVER */', source[:source.index('static const struct of_device_id')]))


if __name__ == '__main__':
    unittest.main()
