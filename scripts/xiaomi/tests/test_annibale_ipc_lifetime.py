# SPDX-License-Identifier: GPL-2.0-only
"""Device lifecycle tests with simulated kernel resources and failed acquisitions."""
from pathlib import Path
import re
import unittest

from test_annibale_r52 import compile_run, extract

HERE = Path(__file__).resolve().parent
DRIVERS = HERE.parents[2] / 'drivers'


def driver(name):
    source = (DRIVERS / name).read_text()
    return re.sub(r'^#include .+$', '', source, flags=re.M)


class AnnibaleIPCLifetime(unittest.TestCase):
    def test_sleepstate_bridge_and_packet_ports(self):
        packet = re.sub(r'/\*.*?\*/', '', driver('rpmsg/glink_pkt.c'), flags=re.S)
        self.assertNotIn('module_exit(', packet)
        self.assertIn('.suppress_bind_attrs = true', packet)
        self.assertIn('hash_del_rcu(&gpdev->endpoint);', packet)
        self.assertLess(packet.index('hash_del_rcu('), packet.index('synchronize_rcu();'))
        names = ('glink_pkt_register_locked', 'glink_pkt_unregister_locked',
                 'glink_pkt_put_user', 'glink_pkt_open', 'glink_pkt_release',
                 'glink_pkt_release_device', 'glink_pkt_init_rpmsg',
                 'glink_pkt_create_device', 'glink_pkt_deinit', 'glink_pkt_probe',
                 'glink_pkt_remove')
        fixture = (HERE / 'annibale_ipc_lifetime_fixture.c').read_text()
        compile_run(fixture.replace('/* SLEEP */', driver('soc/qcom/smp2p_sleepstate.c'))
                    .replace('/* BRIDGE */', driver('soc/qcom/qsee_ipc_irq_bridge.c'))
                    .replace('/* PACKET */', '\n'.join(extract(packet, name) for name in names)))


if __name__ == '__main__':
    unittest.main()
