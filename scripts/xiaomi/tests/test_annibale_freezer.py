# SPDX-License-Identifier: GPL-2.0-only
"""Run the real freezer registration operations with a userspace lock."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class FreezerGuardTests(unittest.TestCase):
    def test_ownership_and_concurrent_removal(self):
        root = Path(__file__).resolve().parents[3]
        src = (root / 'kernel/cgroup/legacy_freezer.c').read_text()
        body = src[src.index('int freezer_register_attach_guard('):]
        code = r"""
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include "cgroup_freezer_guard.h"
#define EXPORT_SYMBOL_GPL(name)
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static void cgroup_lock(void) { assert(!pthread_mutex_lock(&lock)); }
static void cgroup_unlock(void) { assert(!pthread_mutex_unlock(&lock)); }
static struct {
    freezer_attach_guard_t can_attach;
    void (*cancel_attach)(void);
} freezer_cgrp_subsys;
""" + body + r"""
static atomic_int entered, retiring, retired;
static void cancel(void) {}
static int other(struct cgroup_taskset *t) { return 0; }
static int guard(struct cgroup_taskset *t)
{
    atomic_store(&entered, 1);
    while (!atomic_load(&retiring)) sched_yield();
    assert(!atomic_load(&retired));
    return -EPERM;
}
static void *migrate(void *unused)
{
    cgroup_lock();
    assert(freezer_cgrp_subsys.can_attach(NULL) == -EPERM);
    cgroup_unlock();
    return NULL;
}
static void *remove_guard(void *unused)
{
    while (!atomic_load(&entered)) sched_yield();
    atomic_store(&retiring, 1);
    freezer_unregister_attach_guard(guard);
    atomic_store(&retired, 1);
    return NULL;
}
int main(void)
{
    pthread_t sender, remover;
    assert(freezer_register_attach_guard(NULL) == -EINVAL);
    freezer_cgrp_subsys.cancel_attach = cancel;
    assert(freezer_register_attach_guard(guard) == -EBUSY);
    assert(!freezer_cgrp_subsys.can_attach);
    freezer_cgrp_subsys.cancel_attach = NULL;
    assert(!freezer_register_attach_guard(guard));
    assert(freezer_register_attach_guard(other) == -EBUSY);
    freezer_unregister_attach_guard(other);
    assert(freezer_cgrp_subsys.can_attach == guard);
    assert(!pthread_create(&sender, NULL, migrate, NULL));
    assert(!pthread_create(&remover, NULL, remove_guard, NULL));
    assert(!pthread_join(sender, NULL));
    assert(!pthread_join(remover, NULL));
    assert(retired && !freezer_cgrp_subsys.can_attach);
    assert(!freezer_register_attach_guard(other));
    freezer_unregister_attach_guard(other);
    return 0;
}
"""
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / 'guard'
            subprocess.run(['cc', '-std=c11', '-O2', '-pthread', '-Werror', '-Wall',
                            '-iquote', str(root / 'include/linux'), '-x', 'c', '-',
                            '-o', str(exe)], input=code, text=True, check=True)
            subprocess.run([exe], check=True, timeout=10)


if __name__ == '__main__':
    unittest.main()
