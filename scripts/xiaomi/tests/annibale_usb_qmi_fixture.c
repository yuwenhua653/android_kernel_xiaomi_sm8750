// SPDX-License-Identifier: GPL-2.0-only
/* Real callback locks. Only the platform, ALSA, QMI and IOMMU endpoints are mocked. */
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define __exit
#define SNDRV_CARDS 4
#define GFP_KERNEL 0
#define THIS_MODULE NULL
#define NUM_LOG_PAGES 10
#define IOVA_XFER_RING_BASE 0x1000
#define IOVA_XFER_RING_MAX 0x3000
#define IOVA_XFER_BUF_BASE 0x4000
#define IOVA_XFER_BUF_MAX 0x9000
#define QMI_UAUDIO_STREAM_REQ_MSG_V01_MAX_MSG_LEN 46
#define UAUDIO_STREAM_SERVICE_ID_V01 1
#define UAUDIO_STREAM_SERVICE_VERS_V01 1
#define USB_AUDIO_DEV_DISCONNECT_V01 1
#define EPROBE_DEFER 517
#define uaudio_dbg(...) ((void)0)
#define uaudio_err(...) ((void)0)
#define dev_err_probe(dev,err,...) (err)
#define READ_ONCE(v) (v)
#define WRITE_ONCE(v,x) ((v) = (x))
#define DEFINE_MUTEX(n) pthread_mutex_t n = PTHREAD_MUTEX_INITIALIZER
#define mutex_lock(p) assert(!pthread_mutex_lock(p))
#define mutex_unlock(p) assert(!pthread_mutex_unlock(p))
static void end_lock(pthread_mutex_t **m) { mutex_unlock(*m); }
static pthread_mutex_t *begin_lock(pthread_mutex_t *m) { mutex_lock(m); return m; }
#define guard(type) pthread_mutex_t *held __attribute__((cleanup(end_lock))) = begin_lock
typedef unsigned char u8;
typedef unsigned int u32;
typedef uintptr_t phys_addr_t;
typedef int atomic_t;
typedef int wait_queue_head_t;
#define atomic_read(v) (*(v))
#define atomic_set(v,n) (*(v) = (n))
#define wake_up(w) (++*(w))
#define wait_event_interruptible_timeout(w,test,ms) ((test) ? 1 : 0)
struct device { void *bus, *of_node; void *managed[4]; int managed_count; };
struct platform_device { struct device dev; void *data; };
#define platform_get_drvdata(p) ((p)->data)
#define platform_set_drvdata(p,v) ((p)->data = (v))
struct qmi_handle { int initialized; };
struct sockaddr_qrtr { unsigned int sq_node, sq_port, sq_family; };
struct qmi_uaudio_stream_ind_msg_v01 { int dev_event, slot_id, controller_num, controller_num_valid; };
struct iommu_domain { int attached; };
struct usb_device { unsigned int slot_id; };
struct xhci_sideband { int live; };
struct snd_card {int number;};
struct snd_usb_audio { struct snd_card *card; struct usb_device *dev; pthread_mutex_t mutex; };
struct list_head { struct list_head *next, *prev; };
#define INIT_LIST_HEAD(l) do { (l)->next = (l); (l)->prev = (l); } while (0)
#define list_for_each_entry_safe(it,tmp,h,field) \
	for ((it)=(void *)(h)->next; &(it)->field != (h) && ((tmp)=(void *)(it)->field.next, 1); (it)=(tmp))
static void list_del(struct list_head *l)
{
	l->prev->next = l->next;
	l->next->prev = l->prev;
}
/* STRUCTS */
static struct iommu_domain domain;
static struct xhci_sideband sb;
static int fail_at, alloc_count, no_log, ops, servers, handles, domains, logs, pins;
static int releases, driver_gone, qmi_drain, usb_drain, iovas, pin_fail, sb_fail;
static int uaudio_stream_req_handlers[2], uaudio_svc_ops_options, offload_ops, uaudio_qmi_driver;
static void *devm_kzalloc(struct device *dev, size_t n, int flags)
{
	void *p;

	if (++alloc_count == fail_at)
		return NULL;
	p = calloc(1, n);
	assert(p);
	dev->managed[dev->managed_count++] = p;
	return p;
}
static void reap(struct device *dev)
{
	while (dev->managed_count)
		free(dev->managed[--dev->managed_count]);
	alloc_count = 0;
}
static void add_iova(struct list_head *head)
{
	struct iova_info *info = calloc(1, sizeof(*info));

	assert(info);
	iovas++;
	info->list.next = head;
	info->list.prev = head->prev;
	head->prev->next = &info->list;
	head->prev = &info->list;
}
static void kfree(void *p) { assert(p && iovas-- > 0); free(p); }
static int of_property_read_u32(void *n, const char *key, unsigned int *value)
{
	int id = strstr(key, "stream") ? 4 : 5;
	*value = id;
	return id == fail_at ? -ENOENT : 0;
}
static struct iommu_domain *iommu_domain_alloc(void *bus)
{
	if (fail_at == 6)
		return NULL;
	assert(!domains++);
	return &domain;
}
static int iommu_attach_device(struct iommu_domain *d, struct device *dev)
{
	if (fail_at == 7)
		return -EPROBE_DEFER;
	assert(!d->attached++);
	return 0;
}
static void iommu_detach_device(struct iommu_domain *d, struct device *dev)
{
	assert(!handles && !uaudio_svc && !uaudio_qdev && !ops && !iovas);
	assert(d->attached-- == 1);
}
static void iommu_domain_free(struct iommu_domain *d)
{
	assert(!d->attached && domains-- == 1);
}
static void *ipc_log_context_create(int n, const char *name, int ver)
{
	if (no_log)
		return NULL;
	assert(!logs++);
	return &logs;
}
static void ipc_log_context_destroy(void *log)
{
	assert(log && !ops && !handles && logs-- == 1);
}
static void uaudio_qmi_bye_cb(struct qmi_handle *, unsigned int);
static void uaudio_qmi_svc_disconnect_cb(struct qmi_handle *, unsigned int, unsigned int);
static int qmi_handle_init(struct qmi_handle *h, int size, void *callbacks, void *handlers)
{
	assert(size == 46 && uaudio_qdev && uaudio_qdev->sid == 4 && uaudio_qdev->intr_num == 5);
	assert(uaudio_qdev->xfer_ring_iova_size == 0x2000 && uaudio_qdev->xfer_buf_iova_size == 0x5000);
	assert(domain.attached && !uaudio_accept_request(h));
	if (fail_at == 8)
		return -EPROBE_DEFER;
	assert(!handles++);
	h->initialized = 1;
	uaudio_qmi_bye_cb(h, 1);
	return 0;
}
static int qmi_add_server(struct qmi_handle *hdl, int service, int ver, int instance)
{
	assert(handles && ops && !uaudio_accept_request(hdl));
	if (fail_at == 10)
		return -ENOMEM;
	assert(!servers++);
	return 0;
}
static void qmi_handle_release(struct qmi_handle *hdl)
{
	assert(!ops && hdl->initialized && handles-- == 1);
	assert(uaudio_svc && !uaudio_accept_request(hdl) && domain.attached);
	/* Simulate a last message queued before cancellation. */
	uaudio_qmi_bye_cb(hdl, 1);
	uaudio_qmi_svc_disconnect_cb(hdl, 1, 1);
	qmi_drain++;
	servers = 0;
}
static int snd_usb_register_platform_ops(void *platform_ops)
{
	assert(domain.attached && handles && !ops && !servers);
	if (fail_at == 9)
		return -EEXIST;
	ops = 1;
	return 0;
}
static void snd_usb_unregister_platform_ops(void)
{
	assert(ops-- == 1 && !uaudio_svc->ready && handles);
	assert(!pthread_mutex_trylock(&uaudio_cards_lock));
	mutex_unlock(&uaudio_cards_lock);
	usb_drain++;
}
static void platform_driver_unregister(void *drv) { driver_gone++; }
static bool try_module_get(void *owner)
{
	if (pin_fail)
		return false;
	pins++;
	return true;
}
static void module_put(void *owner) { assert(pins-- > 0); }
static struct xhci_sideband *xhci_sideband_register(struct usb_device *dev)
{
	if (sb_fail)
		return NULL;
	assert(!sb.live++);
	return &sb;
}
static void xhci_sideband_unregister(struct xhci_sideband *s) { assert(s->live-- == 1); }
static void uaudio_dev_cleanup(struct uaudio_dev *dev)
{
	assert(domain.attached);
	dev->udev = NULL;
	dev->in_use = 0;
}
static void uaudio_qmi_disconnect(void)
{
	assert(handles && domain.attached);
	releases++;
}
static int indicate(struct qmi_uaudio_stream_ind_msg_v01 *ind) { return ind->dev_event ? 0 : -EINVAL; }
#define qmi_send_indication(a,b,c,d,e,f) indicate(f)
/* PRODUCTION */
static void check_idle(void)
{
	assert(!ops && !handles && !servers && !logs && !domains && !pins && !iovas);
	assert(!uaudio_svc && !uaudio_qdev && !domain.attached && !sb.live);
}
static void *remove_worker(void *arg)
{
	assert(!uaudio_qmi_plat_remove(arg));
	return NULL;
}
int main(void)
{
	struct platform_device p = {0}, foreign = {0};
	struct snd_card card = { .number = 2 };
	struct usb_device usb = {0};
	struct snd_usb_audio chip = {&card, &usb, PTHREAD_MUTEX_INITIALIZER};
	const int errors[] = {0, -ENOMEM, -ENOMEM, -ENOMEM, -ENOENT, -ENOENT,
			      -ENODEV, -EPROBE_DEFER, -EPROBE_DEFER, -EEXIST, -ENOMEM};
	pthread_t thread;
	struct qmi_handle wrong = {0};
	int attempts;

	uaudio_qmi_plat_exit();
	assert(driver_gone == 1 && !uaudio_qmi_plat_remove(&p));
	for (fail_at = 1; fail_at <= 10; fail_at++) {
		assert(uaudio_qmi_plat_probe(&p) == errors[fail_at]);
		assert(!p.data && !uaudio_qmi_plat_remove(&p));
		check_idle();
		reap(&p.dev);
	}
	assert(usb_drain == 1 && qmi_drain == 2);
	fail_at = 0;
	assert(!uaudio_qmi_plat_probe(&p));
	assert(uaudio_accept_request(uaudio_svc->uaudio_svc_hdl) && !uaudio_accept_request(&wrong));
	assert(uaudio_qmi_plat_probe(&foreign) == -EBUSY && !foreign.data);
	assert(!uaudio_qmi_plat_remove(&foreign) && handles && servers && ops);
	uaudio_svc->client_connected = true;
	uaudio_svc->client_sq.sq_node = 9;
	uaudio_qmi_bye_cb(&wrong, 9);
	assert(!releases);
	uaudio_qmi_bye_cb(uaudio_svc->uaudio_svc_hdl, 9);
	assert(releases == 1 && !uaudio_svc->client_connected);
	pin_fail = 1;
	uaudio_connect(&chip);
	assert(!pins);
	pin_fail = 0;
	sb_fail = 1;
	uaudio_connect(&chip);
	assert(!pins);
	sb_fail = 0;
	uaudio_connect(&chip);
	uaudio_connect(&chip);
	assert(pins == 1 && sb.live);
	uaudio_disconnect(&chip);
	uaudio_disconnect(&chip);
	assert(!pins && !sb.live);
	uaudio_connect(&chip);
	add_iova(&uaudio_qdev->xfer_ring_list);
	add_iova(&uaudio_qdev->xfer_ring_list);
	add_iova(&uaudio_qdev->xfer_buf_list);
	/* The remove thread must wait for a running request, not close its socket. */
	mutex_lock(&uaudio_request_lock);
	assert(!pthread_create(&thread, NULL, remove_worker, &p));
	for (attempts = 0; attempts < 100000; attempts++) {
		if (pthread_mutex_trylock(&uaudio_bind_lock))
			break;
		mutex_unlock(&uaudio_bind_lock);
		sched_yield();
	}
	assert(attempts < 100000 && handles && ops && domain.attached && uaudio_svc->ready);
	mutex_unlock(&uaudio_request_lock);
	assert(!pthread_join(thread, NULL));
	assert(!p.data && !uaudio_qmi_plat_remove(&p));
	check_idle();
	reap(&p.dev);
	no_log = 1;
	assert(!uaudio_qmi_plat_probe(&p) && !logs);
	assert(!uaudio_qmi_plat_remove(&p));
	check_idle();
	reap(&p.dev);
	uaudio_qmi_plat_exit();
	assert(driver_gone == 2 && usb_drain == 3 && qmi_drain == 4);
	puts("PASS: USB QMI probe rollback, duplicate cards, owner-only remove and callback drain");
	return 0;
}
