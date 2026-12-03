# SPDX-License-Identifier: GPL-2.0-only
import re
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run, extract


class ReceiverFirmwareTests(unittest.TestCase):
    def test_receiver_selection_staging_and_writes(self):
        header = (MCA / 'include/mca/common/mca_wireless_fw.h').read_text()
        header = re.sub(r'^#include.*\n', '', header, flags=re.M)
        nu = (MCA / 'mca_hardware_ic/wireless_ic/nuvolta_1652/nuvolta_1652.c').read_text()
        sc = (MCA / 'mca_hardware_ic/wireless_ic/sc96281/sc96281_charger.c').read_text()
        funcs = [extract(nu, 'nuvolta_1652_' + name)
                 for name in ('erase_fw_data', 'program_image', 'download_fw_from_bin',
                              'download_fw', 'set_fw_bin')]
        funcs += [extract(sc, 'sc96281_' + name)
                  for name in ('download_fw', 'download_fw_from_bin', 'set_fw_bin')]
        fixture = (HERE / 'annibale_r55_receiver_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* HEADER */', header)
                    .replace('/* PRODUCTION */', '\n'.join(funcs)))

    def test_gauge_opt_in_and_transport_errors(self):
        gauge = (MCA / 'mca_hardware_ic/fuelgauge_ic/bq27z561/bq27z561.c').read_text()
        names = ['GetCRC8', 'nfg1000_status_ok', 'nfg1000_read_flash_step',
                 'nfg1000_update_flash_step', 'nfg1000_update_APP',
                 'nfg1000_ota_update_check']
        fixture = (HERE / 'annibale_r55_gauge_ota_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */',
                    '\n'.join(extract(gauge, name) for name in names)))

    def test_firmware_policy_errors_and_cleanup(self):
        source = (MCA / 'mca_strategy/strategy_wireless/mca_wireless_revchg.c').read_text()
        names = ['mca_wireless_rev_download_firmware',
                 'mca_wireless_rev_onekey_download_firmware']
        fixture = (HERE / 'annibale_r55_fw_policy_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */',
                    '\n'.join(extract(source, name) for name in names)))
