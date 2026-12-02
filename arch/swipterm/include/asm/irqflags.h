/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_IRQFLAGS_H
#define __ASM_IRQFLAGS_H

#include <asm/current.h>
#include <asm/host.h>
#include <asm/thread_info.h>

static __always_inline struct swipterm_cpu_irq *__cpu_irq(void)
{
	return READ_ONCE(((struct thread_info *)get_current())->irq);
}

static __always_inline unsigned long arch_local_save_flags(void)
{
	return READ_ONCE(__cpu_irq()->enabled);
}

static __always_inline int arch_irqs_disabled_flags(unsigned long flags)
{
	return !flags;
}

static __always_inline int arch_irqs_disabled(void)
{
	return arch_irqs_disabled_flags(arch_local_save_flags());
}

static __always_inline void arch_local_irq_disable(void)
{
	WRITE_ONCE(__cpu_irq()->enabled, 0);
	barrier();
}

static __always_inline void arch_local_irq_enable(void)
{
	barrier();
	WRITE_ONCE(__cpu_irq()->enabled, 1);
	asm volatile("dmb ish" : : : "memory");
	if (unlikely(READ_ONCE(__cpu_irq()->pending)))
		swipterm_kernel_irq_replay();
}

static __always_inline void swipterm_irq_poll(void)
{
	if (unlikely(READ_ONCE(__cpu_irq()->pending)) &&
	    !arch_irqs_disabled())
		swipterm_kernel_irq_replay();
}

static __always_inline unsigned long arch_local_irq_save(void)
{
	unsigned long flags = arch_local_save_flags();

	arch_local_irq_disable();
	return flags;
}

static __always_inline void arch_local_irq_restore(unsigned long flags)
{
	if (flags)
		arch_local_irq_enable();
	else
		arch_local_irq_disable();
}

#endif
