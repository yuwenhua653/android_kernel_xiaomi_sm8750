#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Run the QCOM_STATS provider with emulated SMEM, MMIO and QMP."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]


class StatsProvider(unittest.TestCase):
    def test_routes_bounds_lifetime(self):
        public = (ROOT / 'include/soc/qcom/qcom_stats.h').read_text()
        public = public[public.index('#define DDR_HISTORY'):public.index('#if IS_ENABLED')]
        driver = (ROOT / 'drivers/soc/qcom/qcom_stats.c').read_text()

        def section(start, end):
            return driver[driver.index(start):driver.index(end, driver.index(start))]

        parts = [
            section('#define STAT_TYPE_OFFSET', 'struct appended_stats'),
            section('static DEFINE_MUTEX(sleep_stats_mutex)', 'static inline void get_sleep'),
            section('static const struct stats_config rpmh_v4_data', 'static const struct of_device_id'),
        ]
        functions = [
            section('static bool ddr_stats_is_freq_overtime', 'static int qcom_stats_device_open'),
            section('static inline void get_sleep_stat_name', 'bool has_subsystem_slept('),
            section('static void print_ddr_stats(', 'static int island_stats_show('),
            section('static const char *qcom_stats_ioctl_name', 'static const struct file_operations'),
            section('int ddr_stats_get_residency(', 'int ddr_stats_get_change_his('),
            section('int llc_stats_get_active_scids(', 'static void qcom_print_stats'),
            section('static int qcom_stats_remove(', 'static int qcom_stats_suspend('),
        ]
        source = (HERE / 'annibale_stats_fixture.c').read_text()
        source = source.replace('/* TYPES */', public + '\n'.join(parts))
        source = source.replace('/* PRODUCTION */', '\n'.join(functions))
        with tempfile.TemporaryDirectory(prefix='annibale-stats-') as td:
            src, exe = Path(td) / 'stats.c', Path(td) / 'stats'
            src.write_text(source)
            flags = ['-std=gnu11', '-Wall', '-Wextra', '-Werror', '-pthread',
                     '-Wno-sign-compare', '-Wno-unused-parameter', '-Wno-missing-field-initializers']
            if os.environ.get('MCA_TEST_SANITIZE', '1') != '0':
                flags.extend(['-fsanitize=address,undefined', '-fno-sanitize-recover=all', '-no-pie'])
            subprocess.run([os.environ.get('CC', 'cc'), *flags, src, '-o', exe], check=True)
            subprocess.run([exe], check=True, timeout=20)


if __name__ == '__main__':
    unittest.main()
