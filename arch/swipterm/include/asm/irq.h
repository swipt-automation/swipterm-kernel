/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_IRQ_H
#define __ASM_IRQ_H

#include <asm-generic/irq.h>

struct pt_regs;

void swipterm_do_irq(struct pt_regs *regs);
void swipterm_deliver_irq(struct pt_regs *regs);
void swipterm_timer_interrupt(void);
void swipterm_ipi_interrupt(void);
void swipterm_irq_cpu_init(unsigned int cpu);
bool swipterm_on_irq_stack(unsigned long sp, unsigned long *low,
			   unsigned long *high);

#endif
