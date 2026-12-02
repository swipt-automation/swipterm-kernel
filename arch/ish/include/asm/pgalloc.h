/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PGALLOC_H
#define __ASM_PGALLOC_H

#include <linux/mm.h>

#include <asm-generic/pgalloc.h>

static inline void pud_populate(struct mm_struct *mm, pud_t *pudp, pmd_t *pmdp)
{
	set_pud(pudp, (pud_t) { (p4d_t) { __pgd(__pa(pmdp) | PMD_TYPE_TABLE) } });
}

static inline void pmd_populate_kernel(struct mm_struct *mm, pmd_t *pmdp,
				       pte_t *ptep)
{
	set_pmd(pmdp, __pmd(__pa(ptep) | PMD_TYPE_TABLE));
}

static inline void pmd_populate(struct mm_struct *mm, pmd_t *pmdp,
				pgtable_t ptep)
{
	set_pmd(pmdp, __pmd(page_to_phys(ptep) | PMD_TYPE_TABLE));
}

static inline pgd_t *pgd_alloc(struct mm_struct *mm)
{
	return (pgd_t *)__get_free_page(GFP_PGTABLE_USER);
}

#define __pte_free_tlb(tlb, pte, addr)					\
do {									\
	pagetable_pte_dtor(page_ptdesc(pte));				\
	tlb_remove_page_ptdesc((tlb), page_ptdesc(pte));		\
} while (0)

#define __pmd_free_tlb(tlb, pmdp, addr)					\
do {									\
	pagetable_pmd_dtor(virt_to_ptdesc(pmdp));			\
	tlb_remove_page_ptdesc((tlb), virt_to_ptdesc(pmdp));		\
} while (0)

#endif
