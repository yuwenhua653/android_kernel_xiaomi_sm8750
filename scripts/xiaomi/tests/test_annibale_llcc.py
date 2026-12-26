# SPDX-License-Identifier: GPL-2.0-only
"""Run LLCC probe, sysfs, timer, and teardown functions with host fault injection."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract

ROOT = Path(__file__).resolve().parents[3] / 'drivers/soc/qcom'
SOURCE = (ROOT / 'llcc_perfmon.c').read_text()


class AnnibaleLlcc(unittest.TestCase):
    def test_perfmon_lifetime(self):
        fixture = Path(__file__).with_name('test_annibale_llcc_fixture.c').read_text()
        headers = (ROOT / 'llcc_events.h').read_text() + (ROOT / 'llcc_perfmon.h').read_text()
        structs = SOURCE[SOURCE.index('#define LLCC_PERFMON_NAME'):
                         SOURCE.index('static inline int llcc_bcast_write')]
        funcs = ('llcc_bcast_write', 'llcc_bcast_read', 'llcc_bcast_modify',
                 'perfmon_counter_dump', 'perfmon_counter_dump_show',
                 'llcc_perfmon_stop', 'llcc_perfmon_start', 'perfmon_start_store',
                 'perfmon_ns_periodic_dump_store', 'llcc_register_event_port',
                 'llcc_perfmon_dump_work', 'llcc_perfmon_timer_handler',
                 'llcc_perfmon_quiesce', 'llcc_perfmon_probe', 'llcc_perfmon_remove')
        body = '\n'.join(extract(SOURCE, name) for name in funcs)
        compile_run(fixture.replace('/* STRUCTS */', headers + structs)
                    .replace('/* DRIVER */', body))


    def test_parent_child_rollback(self):
        source = (ROOT / 'llcc-qcom.c').read_text()
        fixture = Path(__file__).with_name('test_annibale_llcc_parent.c').read_text()
        functions = ('qcom_llcc_unregister_edac', 'qcom_llcc_register_children',
                     'qcom_llcc_remove')
        code = '\n'.join(extract(source, name) for name in functions)
        compile_run(fixture.replace('/* DRIVER */', code))


if __name__ == '__main__':
    unittest.main()
