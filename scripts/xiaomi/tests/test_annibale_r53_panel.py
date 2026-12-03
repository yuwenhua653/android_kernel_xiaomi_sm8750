# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the notifier detach barrier with an in-flight sleeping handler."""
from pathlib import Path
import unittest

from test_annibale_r52 import BASE, compile_run


class PanelNotifierTests(unittest.TestCase):
    def test_synchronous_detach(self):
        root = Path(__file__).resolve().parents[3]
        header = (root / "include/linux/soc/qcom/panel_event_notifier.h").read_text()
        source = (root / "drivers/soc/qcom/panel_event_notifier.c").read_text()
        public = header[header.index("enum panel_event_notifier_tag {"):header.index("#if IS_ENABLED")]
        registry = source[source.index("struct panel_event_notifier_entry {"):
                          source.index("static int __init")]
        fixture = Path(__file__).with_name("annibale_r53_panel_fixture.c").read_text()
        for config in ("", "#define CONFIG_MI_THERMAL_INTERFACE_MODULE 1\n"):
            with self.subTest(annibale_thermal=bool(config)):
                compile_run(BASE + config + fixture.replace("/* PRODUCTION */", public + registry))


if __name__ == "__main__":
    unittest.main()
