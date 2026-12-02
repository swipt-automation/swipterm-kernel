// SPDX-License-Identifier: GPL-2.0-only
#include <linux/init.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/pgtable.h>

#include <asm/sections.h>

unsigned long swipterm_page_offset __ro_after_init;
phys_addr_t swipterm_phys_offset __ro_after_init;
unsigned long swipterm_vmalloc_start __ro_after_init;
unsigned long swipterm_vmalloc_end __ro_after_init;
struct page *swipterm_zero_page __ro_after_init;
EXPORT_SYMBOL(swipterm_page_offset);
EXPORT_SYMBOL(swipterm_phys_offset);
EXPORT_SYMBOL(swipterm_zero_page);

pgd_t swapper_pg_dir[PTRS_PER_PGD] __page_aligned_bss;

static const pgprot_t protection_map[16] = {
	[VM_NONE]				= PAGE_NONE,
	[VM_READ]				= PAGE_READONLY,
	[VM_WRITE]				= PAGE_READONLY,
	[VM_WRITE | VM_READ]			= PAGE_READONLY,
	[VM_EXEC]				= PAGE_READONLY_EXEC,
	[VM_EXEC | VM_READ]			= PAGE_READONLY_EXEC,
	[VM_EXEC | VM_WRITE]			= PAGE_READONLY_EXEC,
	[VM_EXEC | VM_WRITE | VM_READ]		= PAGE_READONLY_EXEC,
	[VM_SHARED]				= PAGE_NONE,
	[VM_SHARED | VM_READ]			= PAGE_READONLY,
	[VM_SHARED | VM_WRITE]			= PAGE_SHARED,
	[VM_SHARED | VM_WRITE | VM_READ]	= PAGE_SHARED,
	[VM_SHARED | VM_EXEC]			= PAGE_READONLY_EXEC,
	[VM_SHARED | VM_EXEC | VM_READ]		= PAGE_READONLY_EXEC,
	[VM_SHARED | VM_EXEC | VM_WRITE]	= PAGE_SHARED_EXEC,
	[VM_SHARED | VM_EXEC | VM_WRITE | VM_READ] = PAGE_SHARED_EXEC,
};
DECLARE_VM_GET_PAGE_PROT

void __init paging_init(void)
{
	unsigned long max_zone_pfns[MAX_NR_ZONES] = { };
	void *zero;

	min_low_pfn = PFN_UP(memblock_start_of_DRAM());
	max_low_pfn = max_pfn = PFN_DOWN(memblock_end_of_DRAM());
	max_mapnr = max_pfn - ARCH_PFN_OFFSET;
	high_memory = __va(PFN_PHYS(max_low_pfn) - 1) + 1;

	max_zone_pfns[ZONE_NORMAL] = max_low_pfn;
	free_area_init(max_zone_pfns);

	zero = memblock_alloc(PAGE_SIZE, PAGE_SIZE);
	if (!zero)
		panic("Failed to allocate the zero page\n");
	swipterm_zero_page = virt_to_page(zero);
}

void __init mem_init(void)
{
	memblock_free_all();
}

/* The image is outside of the linear map and owned by the host loader. */
void free_initmem(void)
{
}
