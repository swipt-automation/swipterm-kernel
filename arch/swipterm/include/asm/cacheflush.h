/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_CACHEFLUSH_H
#define __ASM_CACHEFLUSH_H

#include <linux/page-flags.h>

#define PG_dcache_clean		PG_arch_1

void swipterm_vmap_sync(unsigned long start, unsigned long end);
bool swipterm_vmap_range_valid(unsigned long start, unsigned long end,
			       bool write);

#define flush_cache_vmap(start, end)		swipterm_vmap_sync(start, end)
#define flush_cache_vmap_early(start, end)	swipterm_vmap_sync(start, end)

#define ARCH_IMPLEMENTS_FLUSH_DCACHE_PAGE 1
void flush_dcache_folio(struct folio *folio);
#define flush_dcache_folio flush_dcache_folio
static inline void flush_dcache_page(struct page *page)
{
	flush_dcache_folio(page_folio(page));
}

void copy_to_user_page(struct vm_area_struct *vma, struct page *page,
		       unsigned long vaddr, void *dst, const void *src,
		       unsigned long len);
#define copy_to_user_page copy_to_user_page

#include <asm-generic/cacheflush.h>

#endif
