# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the Annibale HAL field buffers, QoS selection and typed notifications."""

from pathlib import Path
import unittest

from test_annibale_r52 import BASE, compile_run, extract


class ThermalHalTests(unittest.TestCase):
    def test_board_temperature_and_frequency(self):
        root = Path(__file__).resolve().parents[3]
        src = (root / "drivers/thermal/mi_thermal_interface.c").read_text()
        helpers = (root / "drivers/thermal/mi_thermal_hal.h").read_text()
        event = (root / "drivers/power/supply/mca-oss/include/mca/common/mca_event.h").read_text()
        types = event[event.index("enum mca_event_type {"):event.index("};", event.index("enum mca_event_code {")) + 2]
        body = (Path(__file__).with_name("annibale_thermal_hal_fixture.c").read_text()
                .replace("/* ENUMS */", types).replace("/* HELPERS */", helpers)
                .replace("/* CALLBACK */", extract(src, "board_temp_store")))
        compile_run(BASE + body)


if __name__ == "__main__":
    unittest.main()
