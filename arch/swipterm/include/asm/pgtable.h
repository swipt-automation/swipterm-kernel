/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PGTABLE_H
#define __ASM_PGTABLE_H

#include <linux/bits.h>
#include <linux/sizes.h>

#include <asm/page.h>
#include <asm/pgtable-hwdef.h>

#include <asm-generic/pgtable-nopud.h>

#define PMD_SHIFT		25
#define PMD_SIZE		(_AC(1, UL) << PMD_SHIFT)
#define PMD_MASK		(~(PMD_SIZE - 1))
#define PGDIR_SHIFT		36
#define PGDIR_SIZE		(_AC(1, UL) << PGDIR_SHIFT)
#define PGDIR_MASK		(~(PGDIR_SIZE - 1))

#define PTRS_PER_PTE		2048
#define PTRS_PER_PMD		2048
#define PTRS_PER_PGD		2048
#define USER_PTRS_PER_PGD	PTRS_PER_PGD

#ifndef __ASSEMBLY__

#include <linux/mm_types.h>
#include <linux/page_table_check.h>
#include <asm/cmpxchg.h>

extern unsigned long swipterm_vmalloc_start, swipterm_vmalloc_end;
#define VMALLOC_START		swipterm_vmalloc_start
#define VMALLOC_END		swipterm_vmalloc_end

extern pgd_t swapper_pg_dir[PTRS_PER_PGD];

extern struct page *swipterm_zero_page;
#define ZERO_PAGE(vaddr)	(swipterm_zero_page)

#define _PAGE_BASE	(PTE_TYPE_PAGE | PTE_AF | PTE_SHARED | PTE_ATTRINDX_NORMAL)
#define _PAGE_USER	(_PAGE_BASE | PTE_USER | PTE_NG | PTE_PXN | PTE_RDONLY)

#define PAGE_KERNEL		__pgprot(_PAGE_BASE | PTE_PXN | PTE_UXN | PTE_WRITE | PTE_DIRTY)
#define PAGE_KERNEL_RO		__pgprot(_PAGE_BASE | PTE_PXN | PTE_UXN | PTE_RDONLY | PTE_DIRTY)
#define PAGE_KERNEL_EXEC	PAGE_KERNEL

#define PAGE_NONE		__pgprot((_PAGE_USER & ~(PTE_VALID | PTE_USER)) | PTE_UXN)
#define PAGE_READONLY		__pgprot(_PAGE_USER | PTE_UXN)
#define PAGE_READONLY_EXEC	__pgprot(_PAGE_USER)
#define PAGE_SHARED		__pgprot(_PAGE_USER | PTE_UXN | PTE_WRITE)
#define PAGE_SHARED_EXEC	__pgprot(_PAGE_USER | PTE_WRITE)

#define pte_ERROR(e)	pr_err("%s:%d: bad pte %016llx\n", __FILE__, __LINE__, pte_val(e))
#define pmd_ERROR(e)	pr_err("%s:%d: bad pmd %016llx\n", __FILE__, __LINE__, pmd_val(e))
#define pgd_ERROR(e)	pr_err("%s:%d: bad pgd %016llx\n", __FILE__, __LINE__, pgd_val(e))

#define PFN_PTE_SHIFT		PAGE_SHIFT
#define pte_pfn(pte)		((unsigned long)((pte_val(pte) & PTE_ADDR_MASK) >> PAGE_SHIFT))
#define pfn_pte(pfn, prot)	__pte(((phys_addr_t)(pfn) << PAGE_SHIFT) | pgprot_val(prot))
#define pte_page(pte)		pfn_to_page(pte_pfn(pte))
#define mk_pte(page, prot)	pfn_pte(page_to_pfn(page), prot)

#define pte_none(pte)		(!pte_val(pte))
#define pte_valid(pte)		(!!(pte_val(pte) & PTE_VALID))
#define pte_present_invalid(pte) \
	((pte_val(pte) & (PTE_VALID | PTE_PRESENT_INVALID)) == PTE_PRESENT_INVALID)
#define pte_present(pte)	(pte_valid(pte) || pte_present_invalid(pte))
#define pte_young(pte)		(!!(pte_val(pte) & PTE_AF))
#define pte_special(pte)	(!!(pte_val(pte) & PTE_SPECIAL))
#define pte_write(pte)		(!!(pte_val(pte) & PTE_WRITE))
#define pte_dirty(pte)		(!!(pte_val(pte) & PTE_DIRTY))
#define pte_user(pte)		(!!(pte_val(pte) & PTE_USER))
#define pte_user_exec(pte)	(!(pte_val(pte) & PTE_UXN))

#define pte_access_permitted(pte, write)				\
	((pte_val(pte) & (PTE_VALID | PTE_USER)) == (PTE_VALID | PTE_USER) && \
	 (!(write) || pte_write(pte)))

static inline pte_t clear_pte_bit(pte_t pte, pteval_t bits)
{
	return __pte(pte_val(pte) & ~bits);
}

static inline pte_t set_pte_bit(pte_t pte, pteval_t bits)
{
	return __pte(pte_val(pte) | bits);
}

/* A writable PTE only drops PTE_RDONLY once it is dirty. */
static inline pte_t pte_mkdirty(pte_t pte)
{
	pte = set_pte_bit(pte, PTE_DIRTY);
	return pte_write(pte) ? clear_pte_bit(pte, PTE_RDONLY) : pte;
}

static inline pte_t pte_mkwrite_novma(pte_t pte)
{
	pte = set_pte_bit(pte, PTE_WRITE);
	return pte_dirty(pte) ? clear_pte_bit(pte, PTE_RDONLY) : pte;
}

static inline pte_t pte_mkclean(pte_t pte)
{
	return set_pte_bit(clear_pte_bit(pte, PTE_DIRTY), PTE_RDONLY);
}

static inline pte_t pte_wrprotect(pte_t pte)
{
	return set_pte_bit(clear_pte_bit(pte, PTE_WRITE), PTE_RDONLY);
}

static inline pte_t pte_mkold(pte_t pte)
{
	return clear_pte_bit(pte, PTE_AF);
}

static inline pte_t pte_mkyoung(pte_t pte)
{
	return set_pte_bit(pte, PTE_AF);
}

static inline pte_t pte_mkspecial(pte_t pte)
{
	return set_pte_bit(pte, PTE_SPECIAL);
}

static inline pte_t pte_modify(pte_t pte, pgprot_t newprot)
{
	const pteval_t mask = PTE_USER | PTE_PXN | PTE_UXN | PTE_RDONLY |
			      PTE_PRESENT_INVALID | PTE_VALID | PTE_WRITE;

	pte = __pte((pte_val(pte) & ~mask) | (pgprot_val(newprot) & mask));
	return pte_dirty(pte) ? pte_mkdirty(pte) : pte;
}

static inline pgprot_t pte_pgprot(pte_t pte)
{
	return __pgprot(pte_val(pte) & ~PTE_ADDR_MASK);
}

#define pgprot_noncached(prot)		(prot)
#define pgprot_writecombine(prot)	(prot)
#define pgprot_device(prot)		(prot)

void swipterm_sync_icache(struct page *page, unsigned int nr);

static inline void set_pte(pte_t *ptep, pte_t pte)
{
	WRITE_ONCE(*ptep, pte);
}

static inline void set_ptes(struct mm_struct *mm, unsigned long addr,
			    pte_t *ptep, pte_t pte, unsigned int nr)
{
	page_table_check_ptes_set(mm, ptep, pte, nr);

	if (pte_valid(pte) && pte_user(pte) && pte_user_exec(pte) &&
	    !pte_special(pte))
		swipterm_sync_icache(pte_page(pte), nr);

	for (;;) {
		smp_store_release(&pte_val(*ptep), pte_val(pte));
		if (--nr == 0)
			break;
		ptep++;
		pte = __pte(pte_val(pte) + PAGE_SIZE);
	}
}
#define set_ptes set_ptes

static inline void pte_clear(struct mm_struct *mm, unsigned long addr,
			     pte_t *ptep)
{
	WRITE_ONCE(*ptep, __pte(0));
}

#define __HAVE_ARCH_PTEP_GET_AND_CLEAR
static inline pte_t ptep_get_and_clear(struct mm_struct *mm,
				       unsigned long addr, pte_t *ptep)
{
	pte_t pte = __pte(xchg_relaxed(&pte_val(*ptep), 0));

	page_table_check_pte_clear(mm, pte);
	return pte;
}

#define __HAVE_ARCH_PTEP_SET_WRPROTECT
static inline void ptep_set_wrprotect(struct mm_struct *mm,
				      unsigned long addr, pte_t *ptep)
{
	pte_t old = READ_ONCE(*ptep), new;

	do {
		new = pte_wrprotect(old);
	} while (!try_cmpxchg_relaxed(&pte_val(*ptep), &pte_val(old),
				      pte_val(new)));
}

#define __HAVE_ARCH_PTEP_TEST_AND_CLEAR_YOUNG
static inline int ptep_test_and_clear_young(struct vm_area_struct *vma,
					    unsigned long addr, pte_t *ptep)
{
	pte_t old = READ_ONCE(*ptep), new;

	do {
		new = pte_mkold(old);
	} while (!try_cmpxchg_relaxed(&pte_val(*ptep), &pte_val(old),
				      pte_val(new)));
	return pte_young(old);
}

#define pmd_none(pmd)		(!pmd_val(pmd))
#define pmd_present(pmd)	(!!(pmd_val(pmd) & 1))
#define pmd_bad(pmd)		((pmd_val(pmd) & 3) != PMD_TYPE_TABLE)
#define pmd_leaf(pmd)		(false)
#define pmd_pfn(pmd)		((unsigned long)((pmd_val(pmd) & PTE_ADDR_MASK) >> PAGE_SHIFT))
#define pmd_page(pmd)		pfn_to_page(pmd_pfn(pmd))
#define pmd_page_vaddr(pmd)	((unsigned long)__va(pmd_val(pmd) & PTE_ADDR_MASK))
#define pmd_access_permitted(pmd, write)	(false)
#define pmd_young(pmd)		(false)
#define pmd_dirty(pmd)		(false)

static inline void set_pmd(pmd_t *pmdp, pmd_t pmd)
{
	smp_store_release(&pmd_val(*pmdp), pmd_val(pmd));
}

static inline void pmd_clear(pmd_t *pmdp)
{
	set_pmd(pmdp, __pmd(0));
}

/* The PUD level is folded into the PGD. */
#define pud_none(pud)		(!pud_val(pud))
#define pud_present(pud)	(!!(pud_val(pud) & 1))
#define pud_bad(pud)		((pud_val(pud) & 3) != PMD_TYPE_TABLE)
#define pud_leaf(pud)		(false)
#define pud_pfn(pud)		((unsigned long)((pud_val(pud) & PTE_ADDR_MASK) >> PAGE_SHIFT))
#define pud_page(pud)		pfn_to_page(pud_pfn(pud))
#define pud_pgtable(pud)	((pmd_t *)__va(pud_val(pud) & PTE_ADDR_MASK))

static inline void set_pud(pud_t *pudp, pud_t pud)
{
	smp_store_release((pgdval_t *)pudp, pud_val(pud));
}

static inline void pud_clear(pud_t *pudp)
{
	set_pud(pudp, (pud_t) { (p4d_t) { __pgd(0) } });
}

/*
 * Swap entry, PTE_VALID and PTE_PRESENT_INVALID clear:
 *	bit  2		exclusive marker
 *	bits 6-10	type
 *	bits 12-61	offset
 */
#define __SWP_TYPE_SHIFT	6
#define __SWP_TYPE_MASK		0x1f
#define __SWP_OFFSET_SHIFT	12
#define __SWP_OFFSET_MASK	GENMASK_ULL(49, 0)

#define __swp_type(x)		(((x).val >> __SWP_TYPE_SHIFT) & __SWP_TYPE_MASK)
#define __swp_offset(x)		(((x).val >> __SWP_OFFSET_SHIFT) & __SWP_OFFSET_MASK)
#define __swp_entry(type, offset)					\
	((swp_entry_t) {						\
		((unsigned long)(type) << __SWP_TYPE_SHIFT) |		\
		((unsigned long)(offset) << __SWP_OFFSET_SHIFT) })
#define __pte_to_swp_entry(pte)	((swp_entry_t) { pte_val(pte) })
#define __swp_entry_to_pte(swp)	__pte((swp).val)

static inline int pte_swp_exclusive(pte_t pte)
{
	return !!(pte_val(pte) & PTE_SWP_EXCLUSIVE);
}

static inline pte_t pte_swp_mkexclusive(pte_t pte)
{
	return set_pte_bit(pte, PTE_SWP_EXCLUSIVE);
}

static inline pte_t pte_swp_clear_exclusive(pte_t pte)
{
	return clear_pte_bit(pte, PTE_SWP_EXCLUSIVE);
}

static inline void update_mmu_cache_range(struct vm_fault *vmf,
		struct vm_area_struct *vma, unsigned long addr, pte_t *ptep,
		unsigned int nr)
{
}
#define update_mmu_cache(vma, addr, ptep) \
	update_mmu_cache_range(NULL, vma, addr, ptep, 1)

void __init paging_init(void);

#endif

#endif
