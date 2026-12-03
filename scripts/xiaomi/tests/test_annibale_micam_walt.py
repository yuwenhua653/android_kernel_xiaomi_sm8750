# SPDX-License-Identifier: GPL-2.0-only
import unittest

from test_annibale_r52 import BASE, HERE, ROOT, compile_run


class MicamWaltTests(unittest.TestCase):
    def test_callback_lifetime_and_cycle_accounting(self):
        walt = (ROOT / 'kernel/sched/walt/walt.c').read_text()
        header = (ROOT / 'include/linux/sched/mi_cam.h').read_text()
        start = header.index('typedef u64')
        callback_type = header[start:header.index(';', start) + 1]
        hook = walt[walt.index('static DEFINE_MUTEX(micam_cycle_lock);'):]
        hook = hook[:hook.index('\n#endif')]
        fixture = (HERE / 'annibale_micam_walt_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* CALLBACK TYPE */', callback_type)
                    .replace('/* WALT CALLBACK */', hook))

        start = walt.index('update_task_rq_cpu_cycles(struct task_struct *p,')
        update = walt[start:walt.index('\n}', start)]
        self.assertLess(update.index('cycles_delta = cur_cycles - wts->cpu_cycles;'),
                        update.index('cycles_delta = micam_calibrate_cycles(wallclock, cpu, cycles_delta);'))
        self.assertLess(update.index('cycles_delta = micam_calibrate_cycles('),
                        update.index('cycles_delta = cycles_delta * NSEC_PER_MSEC;'))


if __name__ == '__main__':
    unittest.main()
