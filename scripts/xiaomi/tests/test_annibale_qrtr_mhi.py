# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the actual MHI IPCR transmit, probe rollback and teardown paths."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract

HERE = Path(__file__).resolve().parent
SRC = (HERE.parents[2] / 'net/qrtr/mhi.c').read_text()


class IpcrTests(unittest.TestCase):
    def test_queue_and_teardown(self):
        body = SRC[SRC.index('struct qrtr_mhi_dev {'):SRC.index('/* From MHI to QRTR */')]
        for name in ('qcom_mhi_qrtr_ul_callback', 'qrtr_mhi_stop', 'qcom_mhi_qrtr_send',
                     'qrtr_mhi_of_parse', 'qcom_mhi_qrtr_probe', 'qcom_mhi_qrtr_remove'):
            body += extract(SRC, name) + '\n'
        fixture = (HERE / 'annibale_qrtr_mhi_fixture.c').read_text()
        compile_run(fixture.replace('/* PRODUCTION */', body))

    def test_detached_endpoint_does_not_requeue(self):
        core = (HERE.parents[2] / 'net/qrtr/af_qrtr.c').read_text()
        self.assertIn('qrtr_retry_hello(node)', extract(core, 'qrtr_node_enqueue'))
        compile_run('''
#include <assert.h>
struct qrtr_node { int ep_lock, hello_sent, ep, kworker, say_hello; };
#define mutex_lock(lock) assert(++*(lock) == 1)
#define mutex_unlock(lock) assert(--*(lock) == 0)
#define atomic_dec(p) (--*(p))
#define kthread_queue_work(worker, item) (assert(node->ep_lock), ++*(item))
''' + extract(core, 'qrtr_retry_hello') + '''
int main(void)
{
    struct qrtr_node n = { .hello_sent = 1 };
    qrtr_retry_hello(&n);
    assert(!n.say_hello && !n.hello_sent && !n.ep_lock);
    n.hello_sent = n.ep = 1;
    qrtr_retry_hello(&n);
    assert(n.say_hello == 1 && !n.hello_sent && !n.ep_lock);
    return 0;
}
''')
