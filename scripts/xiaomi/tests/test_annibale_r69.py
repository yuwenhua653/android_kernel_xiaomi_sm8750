# SPDX-License-Identifier: GPL-2.0-only
"""Host checks exercise the actual kernel functions and their failure paths."""
from pathlib import Path
import unittest

from test_annibale_ipc_lifetime import driver
from test_annibale_r52 import compile_run, extract

HERE = Path(__file__).resolve().parent


class TestAnnibaleBoard(unittest.TestCase):
    def test_boot_epoch(self):
        fixture = (HERE / 'annibale_r69_stats.c').read_text()
        boot = driver('soc/qcom/boot_stats.c')
        epoch = driver('soc/qcom/msm_show_epoch.c')
        compile_run(fixture.replace('/* BOOT */', boot[:boot.index('module_init(')])
                    .replace('/* EPOCH */', epoch[:epoch.index('#if IS_MODULE')]))

    def test_packet_windows(self):
        fixture = (HERE / 'annibale_r69_rx.c').read_text()
        pkt = driver('rpmsg/glink_pkt.c')
        self.assertNotIn('skb->head =', pkt)
        self.assertNotIn('vm_insert_page(', pkt)
        self.assertNotIn('zap_vma_ptes(', pkt)
        start = pkt.index('struct glink_pkt_slot {')
        end = pkt.index('/**\n * glink_pkt_ioctl()', start)
        msg = pkt[pkt.index('struct glink_pkt_rx {'):pkt.index('static void glink_pkt_kfree_skb')]
        compile_run(fixture.replace('/* CB */', msg).replace('/* WINDOWS */', pkt[start:end]))

    def test_signals(self):
        fixture = (HERE / 'annibale_r69_signals.c').read_text()
        native = driver('rpmsg/qcom_glink_native.c')
        compile_run(fixture.replace('/* NATIVE */', '\n'.join(extract(native, n) for n in (
            'qcom_glink_register_signals_cb', 'qcom_glink_handle_signals',
            'qcom_glink_destroy_ept'))))


if __name__ == '__main__':
    unittest.main()
