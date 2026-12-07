/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_MMU_CONTEXT_H
#define __ASM_MMU_CONTEXT_H

#include <linux/mm_types.h>
#include <linux/sched.h>

#include <asm/page_compat.h>

extern atomic64_t swipterm_next_ctx_id;

#define init_new_context init_new_context
static inline int init_new_context(struct task_struct *tsk,
				   struct mm_struct *mm)
{
	mm->context.ctx_id = atomic64_inc_return(&swipterm_next_ctx_id);
	atomic64_set(&mm->context.tlb_gen, 1);
	mm->context.page_compat = NULL;
	mm->context.force_page_compat = current->mm &&
					current->mm->context.force_page_compat;
	return 0;
}

/* Holds the page_compat records of @oldmm still while fork copies them together with its VMAs. */
static inline void arch_dup_mm_lock(struct mm_struct *oldmm)
{
	if (oldmm->context.page_compat)
		mutex_lock(&oldmm->context.page_compat->lock);
}
#define arch_dup_mm_lock arch_dup_mm_lock

static inline void arch_dup_mm_unlock(struct mm_struct *oldmm)
{
	if (oldmm->context.page_compat)
		mutex_unlock(&oldmm->context.page_compat->lock);
}
#define arch_dup_mm_unlock arch_dup_mm_unlock

static inline int arch_dup_mmap(struct mm_struct *oldmm, struct mm_struct *mm)
{
	if (!oldmm->context.page_compat)
		return 0;
	return swipterm_page_compat_dup(oldmm, mm);
}

static inline void arch_exit_mmap(struct mm_struct *mm)
{
	if (mm->context.page_compat)
		swipterm_page_compat_free(mm);
}

static inline bool arch_vma_access_permitted(struct vm_area_struct *vma,
		bool write, bool execute, bool foreign)
{
	return true;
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
