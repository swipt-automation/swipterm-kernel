// SPDX-License-Identifier: GPL-2.0-only
#include <linux/export.h>
#include <linux/highmem.h>
#include <linux/mm.h>

#include <asm/cacheflush.h>
#include <asm/host.h>

/* The host decodes and compiles EL0 code per physical page. */
void swipterm_sync_icache(struct page *page, unsigned int nr)
{
	struct folio *folio = page_folio(page);

	if (!test_bit(PG_dcache_clean, &folio->flags)) {
		swipterm_host_icache_flush(PFN_PHYS(folio_pfn(folio)),
					   folio_size(folio));
		set_bit(PG_dcache_clean, &folio->flags);
	}
}

void flush_dcache_folio(struct folio *folio)
{
	clear_bit(PG_dcache_clean, &folio->flags);
}
EXPORT_SYMBOL(flush_dcache_folio);

void copy_to_user_page(struct vm_area_struct *vma, struct page *page,
		       unsigned long vaddr, void *dst, const void *src,
		       unsigned long len)
{
	memcpy(dst, src, len);
	if (vma->vm_flags & VM_EXEC)
		swipterm_host_icache_flush(page_to_phys(page) + offset_in_page(vaddr),
					   len);
}
