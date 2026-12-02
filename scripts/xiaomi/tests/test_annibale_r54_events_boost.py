# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import unittest
from test_annibale_r52 import BASE, MCA, compile_run, extract


class ChargeEventTests(unittest.TestCase):
    def run_fixture(self, path, functions, fixture):
        source = (MCA / path).read_text(encoding="utf-8")
        code = "\n".join(extract(source, name) for name in functions)
        harness = Path(__file__).with_name(fixture).read_text(encoding="utf-8")
        compile_run(BASE + harness.replace("/* PRODUCTION */", code))

    def test_full_single_and_batched_events(self):
        self.run_fixture("mca_common/mca_event.c",
                         ["mca_event_format", "mca_event_send_env", "mca_event_send_one",
                          "mca_event_send_multiple", "trigger_store"],
                         "annibale_r54_event_fixture.c")

    def test_boost_threshold_and_register_errors(self):
        self.run_fixture("mca_hardware_ic/boost_ic/hl7603/hl7603.c",
                         ["hl7603_read_threshold", "hl7603_parse_dt",
                          "hl7603_set_voltage_threshold"],
                         "annibale_r54_boost_fixture.c")
