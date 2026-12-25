// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdint.h>
#include <stddef.h>

typedef uintptr_t phys_addr_t;
enum mem_type { MEM_EVENT_RING, MEM_XFER_RING, MEM_XFER_BUF };
#define IOMMU_READ 1
#define IOMMU_WRITE 2
#define IOMMU_CACHE 4
#define GFP_KERNEL 0
#define IOVA_BASE 4096UL
#define uaudio_dbg(...)
#define uaudio_err(...)
#define sg_page(s) ((s)->page)
#define page_to_phys(s) (s)
#define PAGE_ALIGN(v) (((v)+4095UL)&~4095UL)
#define for_each_sg(base,s,n,i) for ((i)=0,(s)=(base); (i)<(n); (i)++, (s)++)
struct scatterlist { size_t offset, length; phys_addr_t page; };
struct sg_table { struct scatterlist *sgl; int nents; };
static struct {
	bool er_mapped;
	int domain, xfer_ring_list, xfer_buf_list;
	unsigned long curr_xfer_ring_iova, curr_xfer_buf_iova;
	size_t xfer_ring_iova_size, xfer_buf_iova_size;
} dev, *uaudio_qdev = &dev;
static int calls, fail, rollbacks;
static size_t reverted, reserved;
static unsigned long uaudio_get_iova(unsigned long *va, size_t *available, int *list, size_t size)
{
	reserved = size;
	return 0x8000;
}
static int iommu_map(int domain, unsigned long va, phys_addr_t pa, size_t size, int prot, int flags)
{
	return ++calls == fail ? -1 : 0;
}
static void uaudio_iommu_unmap(enum mem_type type, unsigned long va, size_t size, size_t mapped)
{
	assert(type == MEM_EVENT_RING || size == reserved);
	assert(mapped <= size);
	reverted = mapped;
	rollbacks++;
}
/* PRODUCTION */
int main(void)
{
	struct scatterlist sg[2] = {{0, 4096, 0x3000}, {0, 4096, 0x9000}};
	struct sg_table tbl = {sg, 2};
	int i;

	for (i = 0; i < 2; i++) {
		calls = 0;
		fail = 1;
		assert(!uaudio_iommu_map(i, false, 0x9000, 4096, NULL));
		assert(!reverted && rollbacks == i+1);
	}
	calls = 0;
	dev.er_mapped = true;
	assert(uaudio_iommu_map(MEM_EVENT_RING, false, 0, 4096, NULL) == IOVA_BASE && !calls);
	dev.er_mapped = false;
	fail = 2;
	assert(!uaudio_iommu_map(MEM_XFER_BUF, true, 0, 8192, &tbl));
	assert(reverted == 4096 && rollbacks == 3);
	fail = calls = 0;
	assert(!uaudio_iommu_map(MEM_XFER_BUF, true, 0, 4096, &tbl));
	assert(calls == 1 && reverted == 4096 && rollbacks == 4);
	assert(!uaudio_iommu_map(MEM_XFER_BUF, true, 0, 12288, &tbl));
	assert(reverted == 8192 && rollbacks == 5);
	assert(uaudio_iommu_map(MEM_XFER_BUF, true, 0, 8192, &tbl) == 0x8000 && rollbacks == 5);
	puts("PASS: IOVA rollback and partial mapping bounds");
	return 0;
}
