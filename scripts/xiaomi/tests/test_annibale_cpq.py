#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Exercise CPQ on host with a synchronous blk-mq fixture."""
from pathlib import Path
import re
import unittest

from test_annibale_r52 import ROOT, compile_run


class AnnibaleCPQ(unittest.TestCase):
    def test_cpq_io(self):
        src = (ROOT / 'block/cpq.c').read_text()
        fixture = Path(__file__).with_name('annibale_cpq_fixture.c').read_text()
        body = src[src.index('static const int read_expire ='):src.index('#define CPQ_ATTR')]
        compile_run(fixture.replace('/* PRODUCTION */', body))

    def test_cpq_registration(self):
        src = (ROOT / 'block/cpq.c').read_text()
        self.assertIn('MODULE_ALIAS("cpq-iosched")', src)
        self.assertRegex(src, r'\.elevator_name\s*=\s*"cpq"')
        self.assertIn('return elv_register(&iosched_cpq_mq);', src)
        self.assertIn('elv_unregister(&iosched_cpq_mq);', src)
        self.assertCountEqual(re.findall(r'^\s*CPQ_ATTR\((\w+)\),', src, re.M),
                              ('read_expire', 'write_expire', 'writes_starved', 'front_merges',
                               'async_depth', 'fifo_batch', 'prio_aging_expire', 'fore_timeout',
                               'back_timeout', 'cpq_log', 'slice_idle', 'io_threshold'))


if __name__ == '__main__':
    unittest.main()
