/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_MMU_CONTEXT_H
#define __ASM_MMU_CONTEXT_H

#include <linux/mm_types.h>
#include <linux/sched.h>

#include <asm-generic/mm_hooks.h>

extern atomic64_t swipterm_next_ctx_id;

#define init_new_context init_new_context
static inline int init_new_context(struct task_struct *tsk,
				   struct mm_struct *mm)
{
	mm->context.ctx_id = atomic64_inc_return(&swipterm_next_ctx_id);
	atomic64_set(&mm->context.tlb_gen, 1);
	return 0;
}

void switch_mm_irqs_off(struct mm_struct *prev, struct mm_struct *next,
			struct task_struct *tsk);
#define switch_mm_irqs_off switch_mm_irqs_off

void switch_mm(struct mm_struct *prev, struct mm_struct *next,
	       struct task_struct *tsk);

void enter_lazy_tlb(struct mm_struct *mm, struct task_struct *tsk);
#define enter_lazy_tlb enter_lazy_tlb

#include <asm-generic/mmu_context.h>

#endif
