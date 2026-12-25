# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the USB audio QMI lifecycle and xHCI ownership with injected failures."""
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
SRC = (ROOT / 'sound/usb/usb_audio_qmi_svc.c').read_text()
SIDE = (ROOT / 'drivers/usb/host/xhci-sideband.c').read_text()


class UsbQmiTests(unittest.TestCase):
    def test_platform_probe_unwind_and_callbacks(self):
        structs = SRC[SRC.index('struct iova_info {'):SRC.index('static void handle_uaudio_stream_req(')]
        funcs = ('uaudio_drop_card', 'uaudio_connect', 'uaudio_disconnect',
                 'uaudio_qmi_bye_cb', 'uaudio_qmi_svc_disconnect_cb', 'uaudio_free_iovas',
                 'uaudio_qmi_plat_probe', 'uaudio_qmi_plat_remove', 'uaudio_qmi_plat_exit')
        logic = '\n'.join(extract(SRC, name) for name in funcs)
        fixture = (HERE / 'annibale_usb_qmi_fixture.c').read_text()
        compile_run(fixture.replace('/* STRUCTS */', structs).replace('/* PRODUCTION */', logic))

    def test_sideband_table_ownership(self):
        fixture = (HERE / 'annibale_xhci_sg_fixture.c').read_text()
        convert = SIDE[SIDE.index('static struct sg_table *'):SIDE.index('static void\n__xhci_sideband_remove_endpoint')]
        logic = convert + '\n' + extract(SRC, 'uaudio_free_sideband_sgt')
        compile_run(fixture.replace('/* PRODUCTION */', logic))
        setup = extract(SRC, 'prepare_qmi_response')
        self.assertEqual(setup.count('xhci_sideband_get_endpoint_buffer('), 2)
        self.assertEqual(setup.count('xhci_sideband_get_event_buffer('), 1)
        self.assertEqual(setup.count('uaudio_free_sideband_sgt(sgt);'), 3)
        self.assertEqual(setup.count('sg_free_table(&xfer_buf_sgt);'), 1)
        self.assertNotIn('kfree(sgt)', setup)
        self.assertNotIn('sg_free_table(sgt)', setup)

    def test_decoded_object_and_error_response(self):
        handlers = SRC[SRC.index('static const struct qmi_msg_handler uaudio_stream_req_handlers'):
                       SRC.index('enum mem_type {')]
        self.assertIn('sizeof(struct qmi_uaudio_stream_req_msg_v01)', handlers)
        self.assertRegex(handlers, r'\},\s*\{\s*\}\s*\};')
        req = extract(SRC, 'handle_uaudio_stream_req')
        self.assertLess(req.index('uaudio_accept_request(handle)'), req.index('svc->client_sq'))
        self.assertLess(req.index('check_valid_request('), req.index('uadev[pcm_card_num]'))
        self.assertNotIn('chip->', req[req.index('response:'):])
        self.assertIn('unsigned int pcm_card_num', extract(SRC, 'check_valid_request'))
        self.assertIn('if (*info_idx < 0)', extract(SRC, 'check_valid_request'))
        self.assertIn('if (card_num >= SNDRV_CARDS)', extract(SRC, 'find_substream'))

    def test_iommu_partial_failure(self):
        fixture = (HERE / 'annibale_uaudio_iova_fixture.c').read_text()
        logic = extract(SRC, 'uaudio_iommu_map')
        compile_run(fixture.replace('/* PRODUCTION */', logic))
