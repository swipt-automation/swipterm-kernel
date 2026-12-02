/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_THREAD_INFO_H
#define __ASM_THREAD_INFO_H

#include <linux/const.h>

#include <asm/page.h>

#define THREAD_SHIFT		14
#define THREAD_SIZE		(_AC(1, UL) << THREAD_SHIFT)
#define THREAD_SIZE_ORDER	(THREAD_SHIFT - PAGE_SHIFT)

#ifndef __ASSEMBLY__
#include <linux/types.h>

register unsigned long current_stack_pointer asm ("sp");

struct swipterm_cpu_irq;

struct thread_info {
	unsigned long		flags;
	int			preempt_count;
	u32			cpu;
	struct swipterm_cpu_irq	*irq;
	unsigned long		cpu_offset;
};

#define INIT_THREAD_INFO(tsk)			\
{						\
	.preempt_count	= INIT_PREEMPT_COUNT,	\
}
#endif

#define TIF_SIGPENDING		0
#define TIF_NEED_RESCHED	1
#define TIF_NOTIFY_RESUME	2
#define TIF_UPROBE		4
#define TIF_NOTIFY_SIGNAL	6
#define TIF_SYSCALL_TRACE	8
#define TIF_SYSCALL_AUDIT	9
#define TIF_SYSCALL_TRACEPOINT	10
#define TIF_SECCOMP		11
#define TIF_SYSCALL_EMU		12
#define TIF_MEMDIE		18
#define TIF_RESTORE_SIGMASK	20
#define TIF_SINGLESTEP		21
#define TIF_TAGGED_ADDR		26

#define _TIF_SIGPENDING		(1UL << TIF_SIGPENDING)
#define _TIF_NEED_RESCHED	(1UL << TIF_NEED_RESCHED)
#define _TIF_NOTIFY_RESUME	(1UL << TIF_NOTIFY_RESUME)
#define _TIF_UPROBE		(1UL << TIF_UPROBE)
#define _TIF_NOTIFY_SIGNAL	(1UL << TIF_NOTIFY_SIGNAL)
#define _TIF_SYSCALL_TRACE	(1UL << TIF_SYSCALL_TRACE)
#define _TIF_SYSCALL_AUDIT	(1UL << TIF_SYSCALL_AUDIT)
#define _TIF_SYSCALL_TRACEPOINT	(1UL << TIF_SYSCALL_TRACEPOINT)
#define _TIF_SECCOMP		(1UL << TIF_SECCOMP)
#define _TIF_SYSCALL_EMU	(1UL << TIF_SYSCALL_EMU)
#define _TIF_SINGLESTEP		(1UL << TIF_SINGLESTEP)

#define _TIF_WORK_MASK		(_TIF_NEED_RESCHED | _TIF_SIGPENDING |	\
				 _TIF_NOTIFY_RESUME | _TIF_UPROBE |	\
				 _TIF_NOTIFY_SIGNAL)
#define _TIF_SYSCALL_WORK	(_TIF_SYSCALL_TRACE | _TIF_SYSCALL_AUDIT | \
				 _TIF_SYSCALL_TRACEPOINT | _TIF_SECCOMP | \
				 _TIF_SYSCALL_EMU)

#endif
