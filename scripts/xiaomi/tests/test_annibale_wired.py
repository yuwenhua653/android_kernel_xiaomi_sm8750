# SPDX-License-Identifier: GPL-2.0-only
"""Run wired MCA callbacks with delayed readers and failed GLINK transfers."""
import re
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class WiredCallbacks(unittest.TestCase):
    def test_notification_payload_length(self):
        sub = (MCA / 'mca_qcom_subpmic_proxy/mca_qcom_subpmic_proxy.c').read_text()
        fixture = (HERE / 'annibale_wired_notify_fixture.c').read_text()
        for root in (MCA, MCA.with_name('mca')):
            with self.subTest(transport=root.name):
                source = (root / 'mca_common/mca_adsp_glink.c').read_text()
                protocol = (root / 'mca_common/mca_glink_protocol.h').read_text()
                event = re.search(r'struct mca_event \{.*?\n\};', source, re.S).group()
                funcs = '\n'.join(extract(source, name) for name in
                                  ('mca_dispatch', 'mca_queue_event', 'mca_rx'))
                code = fixture.replace('/* PROTOCOL */', protocol).replace('/* EVENT */', event)
                code = code.replace('/* TRANSPORT */', funcs)
                compile_run(BASE + code.replace('/* SUBPMIC */', extract(sub, 'qcom_subpmic_notify_cb')))

    def test_subpmic_probe_unwind_and_remove(self):
        source = (MCA / 'mca_qcom_subpmic_proxy/mca_qcom_subpmic_proxy.c').read_text()
        code = '\n'.join(extract(source, name) for name in
                         ('qcom_subpmic_queue_delayed', 'qcom_subpmic_probe', 'qcom_subpmic_remove'))
        fixture = (HERE / 'annibale_wired_unwind_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', code))

    def test_provider_detach(self):
        registry = (MCA / 'include/mca/common/mca_callback_registry.h').read_text()
        registry = re.sub(r'^#include.*\n', '', registry, flags=re.M)
        buck = (MCA / 'mca_platform/mca_platform_buckchg_class.c').read_text()
        names = ('platform_class_buckchg_ops_register', 'platform_class_buckchg_ops_unregister',
                 'platform_class_buckchg_ops_get_online', 'platform_class_buckchg_ops_get_usb_sns_volt')
        source = registry + '\nDEFINE_MCA_CALLBACK_REGISTRY(buckchg_callbacks, 2);\n'
        source += '\n'.join(extract(buck, name) for name in names)
        fixture = (HERE / 'annibale_wired_provider_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', source))

    def test_glink_errors_and_units(self):
        subpmic = (MCA / 'mca_qcom_subpmic_proxy/mca_qcom_subpmic_proxy.c').read_text()
        pd = (MCA / 'mca_protocol/protocol_pd/qcom_tcpc/qcom_adsp_pd_protocol.c').read_text()
        source = '\n'.join(extract(subpmic, name) for name in
                           ('qcom_subpmic_set_qc_volt', 'qcom_subpmic_set_charge_current'))
        source += '\n' + '\n'.join(extract(pd, name) for name in
                        ('adsp_pd_protocol_select_pps_pdo', 'adsp_pd_protocol_get_pps_max_power'))
        fixture = (HERE / 'annibale_wired_glink_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', source))
