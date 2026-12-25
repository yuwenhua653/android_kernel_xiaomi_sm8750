# SPDX-License-Identifier: GPL-2.0-only
"""Host fault injection for the QMI thermal drivers and the socket reset race."""
import os
from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]


def read(name):
    sub = 'soc' if name == 'qmi_interface.c' else 'thermal'
    return (ROOT / 'drivers' / sub / 'qcom' / name).read_text()


def function(source, signature):
    start = source.index(signature)
    return source[start:source.index('\n}', start) + 2]


def execute(program):
    with tempfile.TemporaryDirectory() as d:
        src = Path(d) / 'qmi.c'
        exe = Path(d) / 'qmi'
        src.write_text(program)
        subprocess.run([os.environ.get('HOSTCC', 'cc'), '-std=gnu11', '-pthread',
                        '-Wall', '-Werror', '-O1', '-g', '-fsanitize=address,undefined',
                        '-fno-sanitize-recover=all', '-o', exe, src], check=True)
        subprocess.run([exe], check=True, timeout=10)


COMMON = r"""
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>
#include <pthread.h>
#define container_of(p,t,m) ((t *)((char *)(p)-offsetof(t,m)))
#define IS_ERR(p) ((uintptr_t)(p) > (uintptr_t)-4096)
#define PTR_ERR(p) ((int)(intptr_t)(p))
#define ERR_PTR(e) ((void *)(intptr_t)(e))
#define WRITE_ONCE(p,v) ((p) = (v))
#define smp_store_release(p,v) (*(p) = (v))
#define pr_debug(...) ((void)0)
#define pr_err(...) ((void)0)
#define dev_err(...) ((void)0)
#define AF_QIPCRTR 42
#define EPROBE_DEFER 517
struct sockaddr_qrtr { int family, node, port; };
struct work_struct { int pending; };
struct qmi_service { int node, port; };
struct mutex { int locked; };
static void mutex_lock(struct mutex *m) { assert(!m->locked); m->locked = 1; }
static void mutex_unlock(struct mutex *m) { assert(m->locked); m->locked = 0; }
"""

SUPPORT = r"""
struct device { void *data; };
struct platform_device { struct device dev; void *priv; };
#define platform_set_drvdata(p,d) ((p)->priv = (d))
#define platform_get_drvdata(p) ((p)->priv)
struct list_head { void *child; };
#define list_empty(p) (!(p)->child)
#define list_for_each_entry(v,p,n) for ((v)=(p)->child; (v); (v)=NULL)
struct qmi_handle { int sock; };
struct notifier_block { int (*notifier_call)(struct notifier_block *, unsigned long, void *); };
enum qmi_ts_sensor { ZERO };
typedef int atomic_t;
#define atomic_set(p,v) (*(p)=(v))
enum { PM_HIBERNATION_PREPARE, PM_RESTORE_PREPARE, PM_SUSPEND_PREPARE,
       PM_POST_HIBERNATION, PM_POST_RESTORE, PM_POST_SUSPEND };
#define QMI_CLIENT_NAME_LENGTH 40
#define QMI_TMD_MITIGATION_DEV_ID_LENGTH_MAX_V01 40
static int fail_init, fail_lookup, fail_connect, fail_registration, calls, released, unregistered;
static int kernel_connect(int sock, void *a, size_t n, int flags)
{ assert(sock); return fail_connect ? -EIO : 0; }
#define queue_work(wq,w) ((w)->pending = 1)
static void cancel_work_sync(struct work_struct *w) { w->pending = 0; }
static int do_init(struct qmi_handle *q)
{
    assert(!q->sock);
    if (++calls == fail_init) return -ENOMEM;
    q->sock = calls;
    return 0;
}
#define qmi_handle_init(h,...) do_init(h)
#define qmi_add_lookup(h,...) do_lookup(h)
#define thermal_of_cooling_device_register(...) do_register(qmi_cdev)
#define devm_thermal_of_zone_register(...) do_register(qmi_sens)
static void *do_register(void *child)
{ return fail_registration ? ERR_PTR(-ENODEV) : child; }
#define thermal_cooling_device_unregister(c) do_unregister(c)
#define devm_thermal_of_zone_unregister(d,c) do_unregister(c)
"""

GENERIC = r"""
static int PARSE(struct device *d, struct DATA **out)
{
    if (!d->data) return -EINVAL;
    *out = d->data;
    return 0;
}
static struct qmi_service svc;
static int do_lookup(struct qmi_handle *h)
{
    assert(h->sock);
    if (fail_lookup == h->sock) return -ENOMEM;
    struct INST *i = container_of(h, struct INST, handle);
    struct ITEM *item = i->HEAD.child;
    fail_connect = 1;
    assert(thermal_qmi_new_server(h, &svc) == -EIO);
    assert(!i->svc_arrive_work.pending);
    fail_connect = 0;
    assert(!thermal_qmi_new_server(h, &svc));
    assert(i->svc_arrive_work.pending);
    fail_registration = 1;
    assert(REGISTER(item) == -ENODEV);
    assert(!item->OBJ);
    fail_registration = 0;
    assert(!REGISTER(item));
    item->connection_active = true;
    return 0;
}
static void qmi_handle_release(struct qmi_handle *h)
{
    struct INST *i = container_of(h, struct INST, handle);
    struct ITEM *item = i->HEAD.child;
    assert(h->sock && i->handle_live && i->stopping && !i->mutex.locked);
    assert(!i->svc_arrive_work.pending);
    assert(thermal_qmi_new_server(h, &svc) == -ESHUTDOWN);
    assert(!i->svc_arrive_work.pending);
    if (item->OBJ) {
#ifdef SENSOR
        item->therm_notify_work.pending = 1;
#endif
        thermal_qmi_del_server(h, &svc);
        assert(!item->connection_active);
    }
    h->sock = 0;
    released++;
}
static void do_unregister(void *opaque)
{
    struct ITEM *item = opaque;
    assert(!IS_ERR(item) && item);
    assert(!item->OWNER->mutex.locked && !item->OWNER->handle.sock);
#ifdef SENSOR
    assert(!item->therm_notify_work.pending);
#endif
    unregistered++;
}
"""

PM = r"""
static int fail_pm, active_pm;
static int register_pm_notifier(struct notifier_block *nb)
{
    if (fail_pm) return -EIO;
    active_pm++;
    return 0;
}
static void unregister_pm_notifier(struct notifier_block *nb)
{ assert(active_pm > 0); active_pm--; }
"""

CASES = r"""
static struct platform_device board(int empty)
{
    struct DATA *d = calloc(1, sizeof(*d) + 2*sizeof(struct INST));
    d->count = 2;
    for (int n=0; n<2; n++) {
        struct INST *i = &d->instances[n];
        if (n==empty) continue;
        struct ITEM *item = calloc(1, sizeof(*item));
        i->HEAD.child = item;
        item->OWNER = i;
#ifdef SENSOR
        i->data = d;
#endif
    }
    return (struct platform_device){ .dev.data=d };
}
static void drop(struct platform_device p)
{
    struct DATA *d = p.dev.data;
    for (int n=0; n<2; n++) {
        assert(!d->instances[n].handle.sock);
        free(d->instances[n].HEAD.child);
    }
    free(d);
}
int main(void)
{
    for (int kind=0; kind<2; kind++) for (int n=1; n<=2; n++) {
        struct platform_device p = board(-1);
        calls = released = unregistered = 0;
        fail_init = kind ? 0 : n;
        fail_lookup = kind ? n : 0;
        assert(PROBE(&p)<0);
        assert(released==n-1+kind && unregistered==n-1 && !p.priv);
        drop(p);
    }
    calls = released = unregistered = fail_init = fail_lookup = 0;
    struct platform_device p = board(0);
#ifdef SENSOR
    assert(PROBE(&p)<0 && !released && !calls);
    drop(p);
    p = board(-1);
    fail_pm = 1;
    assert(PROBE(&p)==-EIO && !active_pm && released==2 && unregistered==2);
    fail_pm = 0;
#else
    assert(!PROBE(&p) && calls==1);
    assert(!REMOVE(&p) && released==1 && unregistered==1);
#endif
    drop(p);
    calls = released = unregistered = 0;
    struct platform_device a = board(-1), b = board(-1), bad = {0};
    assert(!PROBE(&a) && !PROBE(&b));
    assert(PROBE(&bad)==-EINVAL && !released);
#ifdef SENSOR
    struct DATA *ad = a.priv, *bd = b.priv;
    ad->pm_nb.notifier_call(&ad->pm_nb, PM_SUSPEND_PREPARE, NULL);
    assert(ad->in_suspend && !bd->in_suspend && active_pm==2);
#endif
    assert(!REMOVE(&a) && released==2 && unregistered==2);
    assert(!REMOVE(&b) && released==4 && unregistered==4);
#ifdef SENSOR
    assert(!active_pm);
#endif
    drop(a);
    drop(b);
    return 0;
}
"""


def driver(sensor):
    t = 'ts' if sensor else 'tmd'
    source = read('qmi_sensors_v2.c' if sensor else 'qmi_cooling.c')
    names = dict(DATA=f'qmi_{t}_data', INST=f'qmi_{t}_instance',
                 PARSE=f'of_get_qmi_{t}_platform_data', OWNER=t,
                 ITEM='qmi_sensor' if sensor else 'qmi_cooling_device',
                 HEAD='ts_sensor_list' if sensor else 'tmd_cdev_list',
                 OBJ='tz_dev' if sensor else 'cdev',
                 REGISTER='qmi_register_sensor_device' if sensor else 'qmi_register_cooling_device',
                 PROBE='qmi_sens_device_probe' if sensor else 'qmi_device_probe',
                 REMOVE='qmi_sens_device_remove' if sensor else 'qmi_device_remove')
    return '\n'.join([
        COMMON, SUPPORT,
        *(f'#define {k} {v}' for k, v in names.items()),
        *(function(source, 'struct ' + names[k] + ' {') + ';'
          for k in ['ITEM', 'INST', 'DATA']),
        '#define SENSOR\n' + PM + function(source, 'static int qmi_sensor_pm_notify(') if sensor else '',
        function(source, 'static int ' + names['REGISTER'] + '('),
        function(source, 'static int thermal_qmi_new_server('),
        function(source, 'static void thermal_qmi_del_server('),
        GENERIC,
        function(source, f'static void qmi_{t}_cleanup('),
        function(source, 'static int ' + names['PROBE'] + '('),
        function(source, 'static int ' + names['REMOVE'] + '('),
        CASES])

HELPER = r"""
#define read_lock_bh(p) assert(pthread_rwlock_rdlock(p) == 0)
#define read_unlock_bh(p) assert(pthread_rwlock_unlock(p) == 0)
#define write_lock_bh(p) assert(pthread_rwlock_wrlock(p) == 0)
#define write_unlock_bh(p) assert(pthread_rwlock_unlock(p) == 0)
#define mutex_lock(p) assert(pthread_mutex_lock(p) == 0)
#define mutex_unlock(p) assert(pthread_mutex_unlock(p) == 0)
#define trace_sk_data_ready(sk) ((void)0)
#define idr_for_each_entry(i,t,n) for ((n)=0, (t)=NULL; (n)<0; (n)++)
#define list_for_each_entry_safe(s,t,l,n) for ((s)=(t)=NULL; (s); (s)=(t))
#define list_for_each_entry(s,l,n) for ((s)=NULL; (s); (s)=NULL)
#define list_del(p) ((void)0)
#define idr_remove(i,n) ((void)0)
#define idr_destroy(i) ((void)0)
#define complete(p) ((void)0)
#define kfree(p) ((void)0)
#define qmi_send_new_lookup(q,s) ((void)0)
#define qmi_send_new_server(q,s) ((void)0)
struct qmi_txn { int result; };
struct sock {
    pthread_rwlock_t sk_callback_lock;
    void *sk_user_data;
    void (*sk_data_ready)(struct sock *);
    void (*sk_error_report)(struct sock *);
};
struct socket { struct sock *sk; int closed; };
struct workqueue_struct { int destroyed; };
struct qmi_handle {
    struct socket *sock;
    pthread_mutex_t sock_lock, txn_lock;
    struct workqueue_struct *wq;
    struct work_struct work;
    struct sockaddr_qrtr sq;
    struct { void (*net_reset)(struct qmi_handle *); } ops;
};
static pthread_barrier_t gap, resume;
static pthread_t resetter;
static _Thread_local int resetting;
static int race;
static struct sock old_sk, new_sk;
static struct socket before, after;
static struct socket *qmi_sock_create(struct sockaddr_qrtr *sq)
{ *sq = (struct sockaddr_qrtr){0}; return &after; }
static void sock_release(struct socket *s)
{ assert(s && !s->closed && !s->sk->sk_user_data); s->closed = 1; }
static void queue_work(struct workqueue_struct *wq, struct work_struct *work)
{ assert(wq && !wq->destroyed); work->pending = 1; }
static void qmi_recv_del_server(struct qmi_handle *q, int node, int port)
{
    if (race==2 && resetting) {
        assert(!q->sock);
        pthread_barrier_wait(&gap);
        pthread_barrier_wait(&resume);
    }
}
static void cancel_work_sync(struct work_struct *w)
{
    if (race) {
        pthread_barrier_wait(&resume);
        assert(!pthread_join(resetter, NULL));
        race = 0;
    }
    w->pending = 0;
}
static void destroy_workqueue(struct workqueue_struct *wq)
{ assert(wq && !wq->destroyed); wq->destroyed = 1; }
"""

HELPER_CASES = r"""
static void *do_reset(void *object)
{
    struct qmi_handle *h = object;
    resetting = 1;
    if (race==1) {
        pthread_barrier_wait(&gap);
        pthread_barrier_wait(&resume);
    }
    qmi_handle_net_reset(h);
    return NULL;
}
static void run_case(int mode)
{
    assert(!pthread_rwlock_init(&old_sk.sk_callback_lock, NULL));
    assert(!pthread_rwlock_init(&new_sk.sk_callback_lock, NULL));
    assert(!pthread_barrier_init(&gap, NULL, 2));
    assert(!pthread_barrier_init(&resume, NULL, 2));
    before = (struct socket){ .sk = &old_sk };
    after = (struct socket){ .sk = &new_sk };
    struct workqueue_struct wq = {0};
    struct qmi_handle h = { .sock = &before, .wq = &wq };
    assert(!pthread_mutex_init(&h.sock_lock, NULL));
    assert(!pthread_mutex_init(&h.txn_lock, NULL));
    qmi_sock_attach(&h);
    old_sk.sk_data_ready(&old_sk);
    assert(h.work.pending);
    if (mode==1 || mode==2) {
        race=mode;
        assert(!pthread_create(&resetter, NULL, do_reset, &h));
        pthread_barrier_wait(&gap);
    } else if (mode==3) {
        qmi_handle_net_reset(&h);
        assert(h.sock == &after && new_sk.sk_user_data == &h);
        h.work.pending=0;
        old_sk.sk_error_report(&old_sk);
        assert(!h.work.pending);
        new_sk.sk_error_report(&new_sk);
        assert(h.work.pending);
    }
    qmi_handle_release(&h);
    assert(before.closed && after.closed == (mode!=0));
    assert(!h.sock && !h.wq && wq.destroyed);
    assert(!old_sk.sk_user_data && !new_sk.sk_user_data);
    qmi_data_ready(&old_sk);
    qmi_data_ready(&new_sk);
    assert(!h.work.pending);
    assert(!pthread_mutex_destroy(&h.sock_lock));
    assert(!pthread_mutex_destroy(&h.txn_lock));
    assert(!pthread_rwlock_destroy(&old_sk.sk_callback_lock));
    assert(!pthread_rwlock_destroy(&new_sk.sk_callback_lock));
    assert(!pthread_barrier_destroy(&gap));
    assert(!pthread_barrier_destroy(&resume));
}
int main(void)
{
    for (int i=0; i<64; i++)
        for (int race_mode=0; race_mode<4; race_mode++)
            run_case(race_mode);
    return 0;
}
"""


def helper():
    s = read('qmi_interface.c')
    base = COMMON[:COMMON.index('struct mutex {')]
    return '\n'.join([base, HELPER,
                      function(s, 'static void qmi_data_ready(struct sock *sk)\n{'),
                      function(s, 'static void qmi_sock_attach('),
                      function(s, 'static void qmi_sock_detach('),
                      function(s, 'static void qmi_handle_net_reset('),
                      function(s, 'void qmi_handle_release('),
                      HELPER_CASES])


class TestQmi(unittest.TestCase):
    def test_cooling(self):
        execute(driver(False))

    def test_sensor(self):
        execute(driver(True))

    def test_reset(self):
        execute(helper())


if __name__ == '__main__':
    unittest.main()
