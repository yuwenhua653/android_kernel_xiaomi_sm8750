// SPDX-License-Identifier: GPL-2.0-only
#include <assert.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdio.h>

#define TRB_SEGMENT_SIZE 4096U
#define GFP_KERNEL 0
struct page { int id; };
struct device { int id; };
struct usb_hcd { struct { struct device *sysdev; } self; };
struct xhci_sideband { struct usb_hcd *xhci; };
struct xhci_segment { struct page *trbs; uintptr_t dma; struct xhci_segment *next; };
struct xhci_ring { struct xhci_segment *first_seg; unsigned int num_segs; };
struct scatterlist { struct page *page; unsigned int length, offset; uintptr_t dma; };
struct sg_table { struct scatterlist *sgl; unsigned int nents; };
#define xhci_to_hcd(x) (x)
#define sg_page(s) ((s)->page)
#define sg_dma_address(s) ((s)->dma)
#define sg_dma_len(s) ((s)->length)
#define for_each_sg(base,sg,n,i) for ((i)=0,(sg)=(base); (i)<(n); (i)++, (sg)++)
static int wrappers, tables, fail_wrapper, fail_output, attempts, fail_dma, malformed;
static void *kzalloc(size_t n, int flags)
{
	if (fail_wrapper)
		return NULL;
	wrappers++;
	return calloc(1, n);
}
static void kfree(void *p)
{
	assert(p && wrappers-- > 0);
	free(p);
}
static int sg_alloc_table(struct sg_table *t, unsigned int count, int flags)
{
	if (fail_output)
		return -1;
	t->nents = count;
	t->sgl = calloc(count, sizeof(*t->sgl));
	assert(t->sgl);
	tables++;
	return 0;
}
static void sg_free_table(struct sg_table *t)
{
	assert(t->sgl && tables-- > 0);
	free(t->sgl);
	t->sgl = NULL;
}
static void sg_set_page(struct scatterlist *s, struct page *page, unsigned int n, unsigned int off)
{
	s->page = page;
	s->length = n;
	s->offset = off;
}
static int dma_get_sgtable(struct device *dev, struct sg_table *t, struct page *page,
			   uintptr_t dma, unsigned int length)
{
	if (++attempts == fail_dma)
		return -1;
	assert(!sg_alloc_table(t, 1, 0));
	sg_set_page(t->sgl, page, malformed ? 1 : length, page->id * 4096U);
	return 0;
}
/* PRODUCTION */
int main(void)
{
	struct usb_hcd hcd = {0};
	struct xhci_sideband sb = { &hcd };
	struct page pages[3] = {{0}, {1}, {2}};
	struct xhci_segment seg[3];
	struct xhci_ring ring = {seg, 3};
	struct sg_table *out;
	int i;

	for (i = 0; i < 3; ++i)
		seg[i] = (struct xhci_segment){&pages[i], 0x4000UL + 4096UL*i, &seg[(i+1)%3]};
	assert(!xhci_ring_to_sgtable(&sb, NULL));
	fail_wrapper = 1;
	assert(!xhci_ring_to_sgtable(&sb, &ring));
	fail_wrapper = 0;
	fail_output = 1;
	assert(!xhci_ring_to_sgtable(&sb, &ring) && !wrappers);
	fail_output = 0;
	for (fail_dma = 1; fail_dma <= 3; fail_dma++) {
		attempts = 0;
		assert(!xhci_ring_to_sgtable(&sb, &ring));
		assert(!tables && !wrappers);
	}
	fail_dma = 0;
	malformed = 1;
	assert(!xhci_ring_to_sgtable(&sb, &ring) && !tables && !wrappers);
	malformed = 0;
	seg[1].next = NULL;
	assert(!xhci_ring_to_sgtable(&sb, &ring) && !tables && !wrappers);
	seg[1].next = &seg[2];
	out = xhci_ring_to_sgtable(&sb, &ring);
	assert(out && out->nents == 3 && tables == 1 && wrappers == 1);
	for (i = 0; i < 3; i++) {
		assert(out->sgl[i].dma == seg[i].dma && out->sgl[i].page == &pages[i]);
		assert(out->sgl[i].length == 4096 && out->sgl[i].offset == i * 4096U);
	}
	uaudio_free_sideband_sgt(out);
	assert(!tables && !wrappers);
	puts("PASS: xHCI segment extraction failures and exactly-once SG release");
	return 0;
}
