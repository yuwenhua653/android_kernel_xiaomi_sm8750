// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#include <errno.h>
#include <stddef.h>
#include <stdbool.h>
typedef uint64_t u64;
#define __user
#define PAGE_SIZE 4096UL
#define PAGE_SHIFT 12
#define PAGE_ALIGNED(x) (!((x) % PAGE_SIZE))
#define DIV_ROUND_UP(a,b) (((a)+(b)-1)/(b))
#define min_t(type,a,b) ((type)(a)<(type)(b)?(type)(a):(type)(b))
#define GFP_KERNEL_ACCOUNT 0
#define __GFP_ZERO 0
#define VM_WRITE 1
#define VM_EXEC 2
#define VM_MAYWRITE 4
#define VM_MAYEXEC 8
#define VM_DONTEXPAND 16
#define VM_DONTCOPY 32
#define VM_DONTDUMP 64
#define VM_FAULT_SIGBUS 1
#define GLINK_PKT_IOCTL_ZC_DONE 2
#define N 16
#define container_of(p,t,f) ((t *)((char *)(p)-offsetof(t,f)))
struct page { unsigned char data[PAGE_SIZE]; };
struct kref { unsigned refs; };
struct xarray { void *items[N]; };
static int fail, allocated, locked, bad_copy, released, woken;
static void *getmem(size_t n) {
	if (fail && !--fail) return NULL;
	allocated++;
	return calloc(1,n);
}
#define kzalloc(n, f) getmem(n)
#define kfree(p) do { free(p); assert(allocated-- > 0); } while (0)
#define alloc_page(f) getmem(sizeof(struct page))
#define __free_page(p) kfree(p)
#define get_page(p) ((void)0)
#define clear_highpage(p) memset(p,0,sizeof(struct page))
#define flush_dcache_page(p) ((void)0)
#define page_address(p) ((p)->data)
#define xa_init(x) ((void)0)
#define xa_destroy(x) ((void)0)
#define xa_load(x,i) ((x)->items[i])
#define xa_for_each(x,i,s) for ((i)=0;(i)<N;(i)++) if (((s)=xa_load(x,i)))
static int xa_insert(struct xarray *x, unsigned long i, void *p, int flags) {
	assert(i < N && !xa_load(x,i));
	if (fail && !--fail) return -ENOMEM;
	xa_load(x,i) = p;
	return 0;
}
#define kref_init(k) ((k)->refs=1)
#define kref_get(k) ((k)->refs++)
#define kref_put(k,fn) do { if (!--(k)->refs) fn(k); } while (0)
typedef int vm_fault_t;
struct file { void *private_data; };
struct vm_area_struct {
	unsigned long vm_start, vm_end, vm_flags, vm_pgoff;
	void *vm_private_data;
	const struct vm_operations_struct *vm_ops;
	struct file *vm_file;
};
struct vm_fault { struct vm_area_struct *vma; struct page *page; unsigned long pgoff; };
struct vm_operations_struct {
	void (*open)(struct vm_area_struct *);
	void (*close)(struct vm_area_struct *);
	vm_fault_t (*fault)(struct vm_fault *);
};
#define vm_flags_set(v,f) ((v)->vm_flags |= (f))
#define vm_flags_clear(v,f) ((v)->vm_flags &= ~(f))
struct sk_buff { unsigned long cb[6]; };
/* CB */
struct glink_pkt_zerocopy_receive { uint64_t address; unsigned length, offset; };
struct glink_pkt_device { int rx_done; struct sk_buff *queue; u64 generation; };
static struct vm_area_struct v;
#define mmap_read_lock(m) assert(!locked++)
#define mmap_read_unlock(m) assert(locked-- == 1)
#define vma_lookup(m,a) ((a)>=v.vm_start && (a)<v.vm_end ? &v : NULL)
#define lockdep_assert_held(p) ((void)0)
#define spin_lock_irqsave(l,f) ((f)=1)
#define spin_unlock_irqrestore(l,f) assert(f)
#define copy_from_user(a,b,n) (memcpy(a,b,n),0)
#define copy_to_user(a,b,n) (bad_copy ? 1 : (memcpy(a,b,n),0))
#define wake_up_interruptible(p) (++woken)
#define skb_queue_head(q,s) (*(q)=(s))
#define glink_pkt_kfree_skb(g,s) (++released)
static struct sk_buff *skb_dequeue(struct sk_buff **q) {
	struct sk_buff *p=*q;
	*q=NULL;
	return p;
}
/* WINDOWS */
static void windows(int inject)
{
	struct glink_pkt_device d = { .rx_done=1, .generation=1 };
	struct file f={&d}, other={&d};
	struct sk_buff sb={0};
	struct glink_pkt_zerocopy_receive z={ .address=0x1000 };
	struct vm_fault fault={ .vma=&v };
	unsigned char data[PAGE_SIZE*2+27];
	int r;
	v=(struct vm_area_struct){.vm_start=0x1000,.vm_end=0x5000,.vm_file=&f};
	fail=inject;
	released=woken=0;
	memset(data,0xab,sizeof(data));
	GLINK_PKT_RX(&sb)->data=data+1;
	GLINK_PKT_RX(&sb)->len=sizeof(data)-1;
	d.queue=&sb;
	r=glink_pkt_mmap(&f,&v);
	if (inject==1) { assert(r==-ENOMEM && !allocated); return; }
	assert(!r && v.vm_ops && glink_pkt_fault(&fault)==VM_FAULT_SIGBUS);
	assert(glink_pkt_mapped_rx(&other,1,&z)==-EINVAL);
	r=glink_pkt_mapped_rx(&f,1,&z);
	if (inject) {
		assert(r==-ENOMEM && woken==1 && !released && d.queue==&sb);
		v.vm_ops->close(&v);
		assert(!allocated && !locked);
		return;
	}
	assert(!r && released==1 && !z.offset && z.length==sizeof(data)-1);
	memset(data,0,sizeof(data));
	assert(!glink_pkt_fault(&fault) && fault.page->data[0]==0xab);
	fault.pgoff=2;
	assert(!glink_pkt_fault(&fault) && fault.page->data[25]==0xab && !fault.page->data[26]);
	d.queue=&sb;
	z.address+=PAGE_SIZE;
	assert(glink_pkt_mapped_rx(&f,1,&z)==-EBUSY && d.queue==&sb);
	assert(glink_pkt_mapped_rx(&f,2,&z)==-EINVAL);
	z.address=0x1000;
	assert(!glink_pkt_mapped_rx(&f,2,&z) && !fault.page->data[25]);
	assert(glink_pkt_mapped_rx(&f,2,&z)==-EINVAL);
	z.address=0x3000;
	assert(glink_pkt_mapped_rx(&f,1,&z)==-ENOSPC && d.queue==&sb);
	z.address=0x1001;
	assert(glink_pkt_mapped_rx(&f,1,&z)==-EINVAL);
	z.address=0x1000;
	GLINK_PKT_RX(&sb)->len=1;
	data[1]=0x65;
	bad_copy=1;
	assert(glink_pkt_mapped_rx(&f,1,&z)==-EFAULT && d.queue==&sb);
	bad_copy=0;
	assert(!glink_pkt_mapped_rx(&f,1,&z) && z.length==1 && released==2);
	fault.pgoff=0;
	assert(!glink_pkt_fault(&fault) && fault.page->data[0]==0x65 && !fault.page->data[1]);
	d.generation++;
	assert(glink_pkt_mapped_rx(&f,2,&z)==-EINVAL && !fault.page->data[0]);
	v.vm_ops->open(&v);
	v.vm_ops->close(&v);
	assert(allocated && !locked);
	v.vm_ops->close(&v);
	assert(!allocated);
}
int main(void) {
	struct file f={0};
	v.vm_flags=VM_WRITE;
	assert(glink_pkt_mmap(&f,&v)==-EPERM);
	v.vm_flags=VM_EXEC;
	assert(glink_pkt_mmap(&f,&v)==-EPERM);
	for (int i=0;i<=10;i++) windows(i);
	return 0;
}
