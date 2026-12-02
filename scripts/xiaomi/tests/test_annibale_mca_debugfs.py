# SPDX-License-Identifier: GPL-2.0-only
"""Exercise the MCA debugfs implementation with simulated debugfs errors."""
import unittest

from test_annibale_r52 import BASE, HERE, MCA, compile_run


class DebugfsGroups(unittest.TestCase):
    def test_file_rollback_owner_removal_and_io(self):
        source = (MCA / 'mca_common/mca_sysfs.c').read_text()
        begin = source.index('static struct dentry *g_mca_dbg_dir;')
        end = source.index('static int mca_debugfs_init(void)', begin)
        source = source[begin:end] + '\n#endif\n'
        fixture = (HERE / 'annibale_mca_debugfs_fixture.c').read_text()
        compile_run(BASE + fixture.replace('/* PRODUCTION */', source))


if __name__ == '__main__':
    unittest.main()
