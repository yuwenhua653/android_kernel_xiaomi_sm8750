# SPDX-License-Identifier: GPL-2.0-only
"""Host checks for BCL SoC, including the thermal core's actual trip comparisons."""
from pathlib import Path
import unittest

from test_annibale_r52 import BASE, ROOT, compile_run, extract


class BclSocTests(unittest.TestCase):
    def test_battery_events_trips_and_lifetime(self):
        thermal = ROOT / 'drivers/thermal'
        driver = (thermal / 'qcom/bcl_soc.c').read_text()
        self.assertIn('MODULE_DEVICE_TABLE(of, bcl_match);', driver)
        driver = driver[driver.index('struct bcl_soc_device {'):
                        driver.index('static const struct of_device_id bcl_match')]
        trip = (thermal / 'thermal_trip.c').read_text()
        core = (thermal / 'thermal_core.c').read_text()
        logic = '\n'.join([
            extract(trip, '__thermal_zone_get_trip'),
            extract(trip, '__thermal_zone_set_trips'),
            extract(core, 'handle_thermal_trip'),
            extract(core, 'update_temperature'),
            extract(core, '__thermal_zone_device_update'),
            extract(core, 'thermal_zone_device_update')])
        fixture = Path(__file__).with_name('annibale_bcl_soc_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* CORE */', logic)
                    .replace('/* DRIVER */', driver))


if __name__ == '__main__':
    unittest.main()
