# SPDX-License-Identifier: GPL-2.0-only
from pathlib import Path
import re
import unittest

from test_annibale_r52 import BASE, MCA, compile_run, extract


class PowerClassTests(unittest.TestCase):
    def test_role_registries_and_sysfs(self):
        for cls, set_op, member in (('cp', 'set_charging_enable', 'cp_set_enable'),
                                    ('loadsw', 'set_lowpower_mode', 'loadsw_set_lowpower_mode')):
            with self.subTest(driver=cls):
                source = (MCA / f'mca_platform/mca_platform_{cls}_class.c').read_text(encoding='utf-8')
                header = (MCA / f'include/mca/platform/platform_{cls}_class.h').read_text(encoding='utf-8')
                structs = source[source.index(f'struct {cls}_provider {{'):
                                 source.index(f'}};', source.index(f'struct platform_{cls}_dev {{')) + 2]
                slots = source[source.index(f'static struct {cls}_provider __rcu *{cls}_providers'):
                               source.index(f'static struct {cls}_provider *{cls}_provider_get')]
                names = source[source.index(f'static const char *const {cls}_dev_list'):
                               source.index(f'static void {cls}_sysfs_remove_groups')]
                funcs = [f'{cls}_provider_get', f'platform_class_{cls}_register_ops',
                         f'platform_class_{cls}_unregister_ops', f'platform_class_{cls}_{set_op}',
                         f'{cls}_sysfs_remove_groups', f'{cls}_sysfs_create_group']
                production = re.sub(r'^#include .+$', '', header, flags=re.M)
                production += '\n'.join([structs, slots, names, *(extract(source, n) for n in funcs)])
                bindings = {
                    'part': f'{cls}_provider', 'part_ops': f'platform_class_{cls}_ops',
                    'class_dev': f'platform_{cls}_dev', 'register_ops': f'platform_class_{cls}_register_ops',
                    'unregister_ops': f'platform_class_{cls}_unregister_ops',
                    'set_option': f'platform_class_{cls}_{set_op}', 'option': member,
                    'platform_slots': f'{cls}_providers', 'dev_count': f'{cls}_num',
                    'dir_list': f'{cls}_dir_list', 'registry_add_groups': f'{cls}_sysfs_create_group',
                    'registry_remove_groups': f'{cls}_sysfs_remove_groups', 'class_max': f'{cls.upper()}_ROLE_MAX',
                    f'MCA_{cls.upper()}_MAX_NUM': f'{cls.upper()}_ROLE_MAX',
                }
                fixture = Path(__file__).with_name('annibale_power_class_fixture.c').read_text(encoding='utf-8')
                macros = ''.join(f'#define {key} {value}\n' for key, value in bindings.items())
                compile_run(BASE + macros + fixture.replace('/* PRODUCTION */', production))
