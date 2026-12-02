# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import unittest

from test_annibale_r52 import compile_run, extract


class WiredVstepTests(unittest.TestCase):
    def test_p11_and_legacy_profiles(self):
        here = Path(__file__).resolve().parent
        mca = here.parents[2] / "drivers/power/supply/mca-oss"
        charger = mca / "mca_strategy/strategy_charger"
        source = (charger / "mca_strategy_quickchg.c").read_text(encoding="utf-8")
        header = (charger / "inc/mca_quick_charger.h").read_text(encoding="utf-8")
        binding = header[header.index("#define VSTEP_PARA_MAX_GROUP"):
                         header.index("/* single cp limit para */")]
        common = (mca / "mca_common/mca_parse_dts.c").read_text(encoding="utf-8")
        functions = [extract(common, name) for name in
                     ("mca_parse_dts_string_index", "mca_parse_dts_count_strings",
                      "mca_parse_dts_string_array")]
        functions += [extract(source, name) for name in
                      ("mca_quick_charge_vstep_u32", "mca_quick_charge_parse_vstep_para",
                       "mca_quick_charge_get_vstep")]
        fixture = (here / "annibale_r54_vstep_fixture.c").read_text(encoding="utf-8")
        compile_run(fixture.replace("/* BINDING */", binding)
                    .replace("/* PRODUCTION */", "\n".join(functions)))

    def test_invalid_table_stops_before_registration(self):
        mca = Path(__file__).resolve().parents[3] / "drivers/power/supply/mca-oss"
        src = (mca / "mca_strategy/strategy_charger/mca_strategy_quickchg.c").read_text(encoding="utf-8")
        probe = extract(src, "mca_quick_charge_probe")
        checked = probe[probe.index("ret = mca_quick_charge_parse_vstep_para(info);"):
                        probe.index("platform_set_drvdata")]
        self.assertRegex(checked, r"if \(ret\) \{[^}]*return ret;")
        self.assertLess(probe.index("platform_set_drvdata"), probe.index("mca_strategy_ops_register"))
