// SPDX-License-Identifier: GPL-2.0-only
#include <linux/bitmap.h>
#include <linux/init.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/pgtable.h>
#include <linux/spinlock.h>

#include <asm/cacheflush.h>
#include <asm/host.h>
#include <asm/setup.h>
#include <asm/tlbflush.h>

static DEFINE_RAW_SPINLOCK(vmap_lock);
static unsigned long *vmap_present __ro_after_init;

void __init swipterm_vmap_init(void)
{
	unsigned long pages = (VMALLOC_END - VMALLOC_START) >> PAGE_SHIFT;

	vmap_present = memblock_alloc(BITS_TO_LONGS(pages) * sizeof(long),
				      SMP_CACHE_BYTES);
	if (!vmap_present)
		panic("Failed to allocate the vmalloc bitmap\n");
}

static pte_t kernel_pte(unsigned long addr)
{
	pmd_t *pmd = pmd_off_k(addr);

	if (!pmd_present(*pmd))
		return __pte(0);
	return ptep_get(pte_offset_kernel(pmd, addr));
}

static unsigned long vmap_index(unsigned long addr)
{
	return (addr - VMALLOC_START) >> PAGE_SHIFT;
}

static unsigned long vmap_addr(unsigned long index)
{
	return VMALLOC_START + (index << PAGE_SHIFT);
}

static void vmap_run(unsigned long start, unsigned long end, pte_t first)
{
	u64 offset = PFN_PHYS(pte_pfn(first)) - PHYS_OFFSET;

	if (swipterm_host_map((void *)start, offset, end - start,
			      pte_write(first) ? SWIPTERM_MAP_WRITE : 0))
		panic("Failed to map %lx-%lx into vmalloc space\n", start, end);
	bitmap_set(vmap_present, vmap_index(start), (end - start) >> PAGE_SHIFT);
}

void swipterm_vmap_sync(unsigned long start, unsigned long end)
{
	unsigned long addr, run = 0, flags;
	pte_t first = __pte(0), pte;

	start &= PAGE_MASK;
	end = PAGE_ALIGN(end);
	if (start < VMALLOC_START || end > VMALLOC_END)
		return;

	raw_spin_lock_irqsave(&vmap_lock, flags);
	for (addr = start; addr < end; addr += PAGE_SIZE) {
		pte = kernel_pte(addr);
		if (run && (!pte_valid(pte) ||
			    pte_pfn(pte) != pte_pfn(first) + ((addr - run) >> PAGE_SHIFT) ||
			    pte_write(pte) != pte_write(first))) {
			vmap_run(run, addr, first);
			run = 0;
		}
		if (!run && pte_valid(pte)) {
			run = addr;
			first = pte;
		}
	}
	if (run)
		vmap_run(run, end, first);
	raw_spin_unlock_irqrestore(&vmap_lock, flags);
}

/* Lazy purges pass ranges spanning live areas; only stale aliases may go. */
void flush_tlb_kernel_range(unsigned long start, unsigned long end)
{
	unsigned long first, last, index, next, flags;

	start = max(start & PAGE_MASK, VMALLOC_START);
	end = min(PAGE_ALIGN(end), VMALLOC_END);
	if (start >= end)
		return;

	last = vmap_index(end);
	raw_spin_lock_irqsave(&vmap_lock, flags);
	for (index = find_next_bit(vmap_present, last, vmap_index(start));
	     index < last;
	     index = find_next_bit(vmap_present, last, next)) {
		first = index;
		next = index;
		while (next < last && test_bit(next, vmap_present) &&
		       !pte_valid(kernel_pte(vmap_addr(next))))
			next++;
		if (next == first) {
			next++;
			continue;
		}
		if (swipterm_host_unmap((void *)vmap_addr(first),
					(next - first) << PAGE_SHIFT))
			panic("Failed to unmap vmalloc space at %lx\n",
			      vmap_addr(first));
		bitmap_clear(vmap_present, first, next - first);
	}
	raw_spin_unlock_irqrestore(&vmap_lock, flags);
}

bool swipterm_vmap_range_valid(unsigned long start, unsigned long end,
			       bool write)
{
	unsigned long addr, flags;
	bool valid = true;
	pte_t pte;

	if (start < VMALLOC_START || end > VMALLOC_END || start >= end)
		return false;

	raw_spin_lock_irqsave(&vmap_lock, flags);
	for (addr = start & PAGE_MASK; addr < PAGE_ALIGN(end); addr += PAGE_SIZE) {
		if (!test_bit(vmap_index(addr), vmap_present)) {
			valid = false;
			break;
		}
		if (write) {
			pte = kernel_pte(addr);
			if (!pte_valid(pte) || !pte_write(pte)) {
				valid = false;
				break;
			}
		}
	}
	raw_spin_unlock_irqrestore(&vmap_lock, flags);
	return valid;
}
