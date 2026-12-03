#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the Annibale yield policy and failed initialization against host shims."""
import unittest

from test_annibale_r52 import BASE, HERE, ROOT, compile_run, extract


class SchedPenalty(unittest.TestCase):
    def test_pacing_controls_and_failed_registration(self):
        source = (ROOT / 'kernel/sched/walt/penalty.c').read_text()
        policy = source[source.index('#define MIN_SLEEP_NS'):
                        source.index('static struct kobj_attribute penalty_headroom_attr')]
        fixture = (HERE / 'annibale_sched_penalty_fixture.c').read_text()
        code = policy + '\n' + extract(source, 'penalty_init')
        compile_run(BASE + fixture.replace('/* PRODUCTION */', code))


if __name__ == '__main__':
    unittest.main()
