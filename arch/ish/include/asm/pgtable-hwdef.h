/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PGTABLE_HWDEF_H
#define __ASM_PGTABLE_HWDEF_H

#define VA_BITS			47

#define PTE_VALID		(_AT(pteval_t, 1) << 0)
#define PTE_TYPE_MASK		(_AT(pteval_t, 3) << 0)
#define PTE_TYPE_PAGE		(_AT(pteval_t, 3) << 0)
#define PTE_ATTRINDX_NORMAL	(_AT(pteval_t, 0) << 2)
#define PTE_USER		(_AT(pteval_t, 1) << 6)
#define PTE_RDONLY		(_AT(pteval_t, 1) << 7)
#define PTE_SHARED		(_AT(pteval_t, 3) << 8)
#define PTE_AF			(_AT(pteval_t, 1) << 10)
#define PTE_NG			(_AT(pteval_t, 1) << 11)
#define PTE_WRITE		(_AT(pteval_t, 1) << 51)
#define PTE_PXN			(_AT(pteval_t, 1) << 53)
#define PTE_UXN			(_AT(pteval_t, 1) << 54)
#define PTE_DIRTY		(_AT(pteval_t, 1) << 55)
#define PTE_SPECIAL		(_AT(pteval_t, 1) << 56)

#define PTE_ADDR_MASK		GENMASK_ULL(47, PAGE_SHIFT)

/* Only meaningful while PTE_VALID is clear. */
#define PTE_PRESENT_INVALID	PTE_NG
#define PTE_SWP_EXCLUSIVE	(_AT(pteval_t, 1) << 2)

#define PMD_TYPE_TABLE		(_AT(pmdval_t, 3) << 0)

#endif
