/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_CURRENT_H
#define __ASM_CURRENT_H

#ifndef __ASSEMBLY__
struct task_struct;

static __always_inline struct task_struct *get_current(void)
{
	struct task_struct *tsk;

	asm("mov %0, x28" : "=r" (tsk));
	return tsk;
}
#define current get_current()
#endif

#endif
