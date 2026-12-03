# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the production PMIC decoder, sysfs handlers and registration lifetime."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


class BootInfoTests(unittest.TestCase):
    def test_bootloader_parameters_and_reason_files(self):
        here = Path(__file__).resolve().parent
        driver = (here.parents[2] / 'drivers/misc/bootinfo.c').read_text()
        with tempfile.TemporaryDirectory() as directory:
            temp = Path(directory)
            source = '\n'.join(line for line in driver.splitlines() if not line.startswith('#include'))
            (temp / 'bootinfo_under_test.inc').write_text(source + '\n')
            binary = temp / 'bootinfo-test'
            subprocess.run([os.environ.get('CC', 'cc'), '-std=gnu11', '-Wall', '-Wextra', '-Werror',
                            '-Wno-unused-parameter', '-fsanitize=undefined', '-fno-sanitize-recover=all',
                            '-I', str(temp), str(here / 'annibale_bootinfo_fixture.c'), '-o', str(binary)],
                           check=True)
            subprocess.run([str(binary)], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
