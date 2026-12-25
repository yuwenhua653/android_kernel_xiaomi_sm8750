// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <pthread.h>
#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include <errno.h>
typedef uint32_t u32;
struct qcom_glink { int close; };
struct rpmsg_device { int retired; unsigned received; };
struct rpmsg_endpoint { bool cb; struct rpmsg_device *rpdev; void *priv; };
struct glink_channel {
	struct rpmsg_endpoint ept;
	int (*signals_cb)(struct rpmsg_device *, void *, u32, u32);
	struct qcom_glink *glink;
	pthread_mutex_t recv_lock;
	unsigned remote_signals;
};
#define CH_INFO(...) ((void)0)
#define dev_err(...) ((void)0)
#define WRITE_ONCE(x,y) ((x)=(y))
#define NATIVE_DTR_SIG 1
#define NATIVE_CTS_SIG 2
#define NATIVE_CD_SIG 4
#define NATIVE_RI_SIG 8
#define TIOCM_DSR 16
#define TIOCM_CTS 32
#define TIOCM_CD 64
#define TIOCM_RI 128
#define spin_lock_irqsave(l,f) do { (f)=1; assert(!pthread_mutex_lock(l)); } while (0)
#define spin_unlock_irqrestore(l,f) do { assert(f); assert(!pthread_mutex_unlock(l)); } while (0)
#define qcom_glink_rx_advance(...) ((void)0)
#define qcom_glink_channel_ref_get(...) (&channel0)
#define qcom_glink_channel_ref_put(...) ((void)0)
#define to_glink_channel(e) ((struct glink_channel *)(e))
#define qcom_glink_send_close_req(g,c) (++(g)->close)
static struct qcom_glink g;
static struct rpmsg_device rp;
static struct glink_channel channel0 = { .glink=&g, .recv_lock=PTHREAD_MUTEX_INITIALIZER };
/* NATIVE */
static int callback(struct rpmsg_device *dev, void *priv, u32 old, u32 val)
{
	assert(dev==&rp && !dev->retired);
	assert(!priv && val==(TIOCM_DSR|NATIVE_DTR_SIG));
	dev->received++;
	return 0;
}
static void *sender(void *unused) {
	for (int i=0; i<10000; i++)
		assert(!qcom_glink_handle_signals(&g,1,NATIVE_DTR_SIG));
	return NULL;
}
int main(void) {
	pthread_t t;
	struct rpmsg_endpoint *e=&channel0.ept;
	assert(qcom_glink_register_signals_cb(e,callback)==-ENODEV);
	e->rpdev=&rp;
	e->cb=true;
	assert(!qcom_glink_register_signals_cb(e,callback));
	assert(!qcom_glink_handle_signals(&g,1,NATIVE_DTR_SIG) && rp.received==1);
	assert(!pthread_create(&t,NULL,sender,NULL));
	qcom_glink_destroy_ept(e);
	rp.retired=1;
	assert(!pthread_join(t,NULL));
	qcom_glink_destroy_ept(e);
	assert(g.close==1 && !channel0.signals_cb && !e->cb);
	assert(qcom_glink_register_signals_cb(e,callback)==-ENODEV);
	assert(!qcom_glink_handle_signals(&g,1,NATIVE_DTR_SIG));
	return 0;
}
