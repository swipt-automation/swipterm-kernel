/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_SWIPTERM_PREEMPT_H
#define __ASM_SWIPTERM_PREEMPT_H

#include <asm/irqflags.h>

#define should_resched __generic_should_resched
#include <asm-generic/preempt.h>
#undef should_resched

static __always_inline bool should_resched(int preempt_offset)
{
	swipterm_irq_poll();
	return __generic_should_resched(preempt_offset);
}

#endif
