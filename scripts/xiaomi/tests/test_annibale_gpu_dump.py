# SPDX-License-Identifier: GPL-2.0-only
"""Run the GPU dump cooling callbacks and probe with simulated resources."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run

HERE = Path(__file__).resolve().parent
SOURCE = (HERE.parents[2] / 'drivers/thermal/qcom/gpu_dump_skip_cdev.c').read_text()


class TestGpuDump(unittest.TestCase):
    def test_probe_failure_retry_and_teardown(self):
        fixture = (HERE / 'test_annibale_gpu_dump_fixture.c').read_text()
        body = SOURCE[SOURCE.index('#define GPU_DUMP_SKIP_CDEV_NAME'):
                      SOURCE.index('static const struct of_device_id')]
        self.assertNotIn('dev_get_drvdata', SOURCE)
        self.assertNotRegex(SOURCE, r'\.remove(?:_new)?\s*=')
        compile_run(fixture.replace('/* DRIVER */', body))


if __name__ == '__main__':
    unittest.main()
