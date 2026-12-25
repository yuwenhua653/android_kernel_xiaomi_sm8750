// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
typedef uint32_t u32;
struct device { void *data; bool pci; };
struct pci_dev { struct device dev; u32 device; };
struct mhi_controller { struct device *cntrl_dev; };
struct mhi_device { struct device dev; struct mhi_controller *mhi_cntrl; };
struct mhi_device_id { int id; };
struct sk_buff { int *sk; int len; };
struct mhi_result { struct sk_buff *buf_addr; };
struct qrtr_endpoint { int (*xmit)(struct qrtr_endpoint *, struct sk_buff *); };
struct completion { int done; };
struct device_node { int enabled; };
typedef int wait_queue_head_t;
static int holds, puts_done, frees, consumed, attempts, busy, queue_rc, linear_rc;
static int signal_rc, wait_rc, prepare_rc, register_rc, stops, unprepared, cancel;
static unsigned long jiffies;
static unsigned char pool[512] __attribute__((aligned(16)));
static struct device_node node;
static struct device_node *dt;
#define DMA_TO_DEVICE 1
#define MHI_EOT 1
#define GFP_KERNEL 0
#define QRTR_EP_NET_ID_AUTO 1
#define READ_ONCE(x) (x)
#define WRITE_ONCE(x,y) ((x)=(y))
#define container_of(p,t,m) ((t *)((char *)(p) - offsetof(t,m)))
#define dev_get_drvdata(d) ((d)->data)
#define dev_set_drvdata(d,v) ((d)->data=(v))
#define devm_kzalloc(d,n,f) (assert((n) <= sizeof(pool)), memset(pool,0,sizeof(pool)))
#define dev_dbg(...) ((void)0)
#define dev_is_pci(d) ((d)->pci)
#define to_pci_dev(d) container_of(d,struct pci_dev,dev)
#define of_find_compatible_node(...) dt
#define of_device_is_available(n) ((n)->enabled)
#define of_property_read_bool(n,k) true
#define of_property_read_u32(n,k,v) (*(v)=strstr(k,"dev-id")?0x1107u:1u,0)
#define of_node_put(n) ((void)0)
#define sock_hold(s) (holds++,++*(s))
#define sock_put(s) (puts_done++,assert(*(s)>0),--*(s))
#define kfree_skb(s) (frees++)
#define consume_skb(s) (consumed++)
#define init_completion(c) ((c)->done=0)
#define init_waitqueue_head(q) (*(q)=0)
#define complete_all(c) ((c)->done=1)
#define wake_up_all(q) (++*(q))
#define wait_for_completion_interruptible(c) (assert((c)->done),signal_rc)
#define msecs_to_jiffies(n) (n)
#define skb_linearize(s) linear_rc
#define mhi_queue_is_full(m,d) (busy>0)
#define wait_event_interruptible_timeout(q,cond,left) \
	(cancel ? (qdev->stopping=true,1L) : (wait_rc<=0 ? wait_rc : ((cond)?(left):wait_rc)))
#define mhi_prepare_for_transfer_autoqueue(m) prepare_rc
#define mhi_unprepare_from_transfer(m) (++unprepared)
#define qrtr_endpoint_register(e,n,r,w) register_rc
static int mhi_queue_skb(struct mhi_device *m, int d, struct sk_buff *s, int len, int flags)
{
	assert(m && d==1 && len==s->len && flags==1);
	attempts++;
	jiffies++;
	if (busy>0) {
		busy--;
		return -EAGAIN;
	}
	return queue_rc;
}
static void qrtr_endpoint_unregister(struct qrtr_endpoint *e);
/* PRODUCTION */
static void qrtr_endpoint_unregister(struct qrtr_endpoint *e)
{
	struct qrtr_mhi_dev *q=container_of(e,struct qrtr_mhi_dev,ep);
	assert(q->stopping && q->prepared.done && q->tx_wait);
	stops++;
}
int main(void)
{
	struct pci_dev pci={.dev.pci=true,.device=0x1107};
	struct mhi_controller c={.cntrl_dev=&pci.dev};
	struct mhi_device m={.mhi_cntrl=&c};
	struct qrtr_mhi_dev *q;
	int sk=0;
	struct sk_buff s={.sk=&sk,.len=24};
	struct mhi_result result={.buf_addr=&s};
	u32 id=0;
	bool rt=true;
	qrtr_mhi_of_parse(&m,&id,&rt);
	assert(!rt && id==1);
	dt=&node;
	qrtr_mhi_of_parse(&m,&id,&rt);
	assert(!rt);
	node.enabled=1;
	pci.device=0x1103;
	qrtr_mhi_of_parse(&m,&id,&rt);
	assert(!rt);
	pci.device=0x1107;
	qrtr_mhi_of_parse(&m,&id,&rt);
	assert(rt && id==1);
	register_rc=-EINVAL;
	assert(qcom_mhi_qrtr_probe(&m,NULL)==-EINVAL && !m.dev.data && stops==0);
	register_rc=0;
	prepare_rc=-EIO;
	assert(qcom_mhi_qrtr_probe(&m,NULL)==-EIO && !m.dev.data && stops==1);
	prepare_rc=0;
	assert(!qcom_mhi_qrtr_probe(&m,NULL));
	q=m.dev.data;
	busy=3;
	wait_rc=1;
	assert(!q->ep.xmit(&q->ep,&s));
	assert(attempts==4 && holds==1 && sk==1 && !frees && !consumed);
	qcom_mhi_qrtr_ul_callback(&m,&result);
	assert(puts_done==1 && !sk && consumed==1);
	queue_rc=-ENODEV;
	assert(q->ep.xmit(&q->ep,&s)==-ENODEV && !sk);
	queue_rc=0;
	wait_rc=0;
	busy=2;
	assert(q->ep.xmit(&q->ep,&s)==-ETIMEDOUT && !sk);
	wait_rc=-EINTR;
	assert(q->ep.xmit(&q->ep,&s)==-EINTR && !sk);
	wait_rc=1;
	busy=10000;
	assert(q->ep.xmit(&q->ep,&s)==-ETIMEDOUT && !sk);
	signal_rc=-EINTR;
	assert(q->ep.xmit(&q->ep,&s)==-EINTR && !sk);
	signal_rc=0;
	linear_rc=-ENOMEM;
	assert(q->ep.xmit(&q->ep,&s)==-ENOMEM && !sk);
	linear_rc=0;
	cancel=1;
	assert(q->ep.xmit(&q->ep,&s)==-ENODEV && !sk);
	assert(holds==puts_done && frees==7);
	qcom_mhi_qrtr_remove(&m);
	assert(stops==2 && !m.dev.data && unprepared==1);
	assert(q->ep.xmit(&q->ep,&s)==-ENODEV && frees==8 && !sk);
	return 0;
}
