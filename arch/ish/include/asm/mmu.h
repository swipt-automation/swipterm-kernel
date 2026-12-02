/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_MMU_H
#define __ASM_MMU_H

#include <linux/atomic.h>

typedef struct {
	u64		ctx_id;
	atomic64_t	tlb_gen;
	void		*vdso;
} mm_context_t;

#endif
