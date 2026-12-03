# SPDX-License-Identifier: GPL-2.0-only
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class HardwareInfoTest(unittest.TestCase):
    def test_minidump_registration_and_sysfs_bounds(self):
        here = Path(__file__).resolve().parent
        driver = here.parents[2] / 'drivers/xiaomi/hardwareinfo.c'
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            for name in ('linux/io.h', 'linux/kobject.h', 'linux/module.h',
                         'linux/mutex.h', 'linux/slab.h', 'linux/sysfs.h',
                         'soc/qcom/minidump.h'):
                h = root / name
                h.parent.mkdir(parents=True, exist_ok=True)
                h.touch()
            cmd = [os.environ.get('CC', 'cc'), '-std=gnu11', '-Wall', '-Werror',
                   '-fsanitize=undefined', '-I', str(root), '-I', str(driver.parent),
                   str(here / 'annibale_hwinfo_fixture.c'), '-o', str(root / 'test')]
            subprocess.run(cmd, check=True)
            subprocess.run([str(root / 'test')], check=True)
