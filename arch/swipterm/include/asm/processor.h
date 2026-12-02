/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PROCESSOR_H
#define __ASM_PROCESSOR_H

#include <linux/const.h>

#define VA_BITS_USER		47
#define TASK_SIZE_MAX		(_AC(1, UL) << VA_BITS_USER)
#define TASK_SIZE		TASK_SIZE_MAX
#define TASK_UNMAPPED_BASE	PAGE_ALIGN(TASK_SIZE / 4)
#define STACK_TOP		TASK_SIZE
#define STACK_TOP_MAX		TASK_SIZE_MAX

#ifndef __ASSEMBLY__

#include <linux/cache.h>
#include <linux/types.h>

#include <asm/el0.h>
#include <asm/irqflags.h>
#include <asm/ptrace.h>

/* Callee-saved state, in the order used by __swipterm_switch(). */
struct cpu_context {
	unsigned long x19_x27[9];
	unsigned long fp;
	unsigned long sp;
	unsigned long pc;
	unsigned long d8_d15[8];
};

struct thread_struct {
	struct cpu_context	ctx;
	struct thread_user	user;
};

#define INIT_THREAD	{ }

static inline void arch_thread_struct_whitelist(unsigned long *offset,
						unsigned long *size)
{
	*offset = offsetof(struct thread_struct, user);
	*size = sizeof(struct thread_user);
}

static __always_inline void cpu_relax(void)
{
	asm volatile("yield" : : : "memory");
	swipterm_irq_poll();
}

#define task_pt_regs(p) \
	((struct pt_regs *)(task_stack_page(p) + THREAD_SIZE) - 1)
#define KSTK_EIP(tsk)	((unsigned long)task_pt_regs(tsk)->pc)
#define KSTK_ESP(tsk)	user_stack_pointer(task_pt_regs(tsk))

struct task_struct;

long set_tagged_addr_ctrl(struct task_struct *task, unsigned long arg);
long get_tagged_addr_ctrl(struct task_struct *task);
#define SET_TAGGED_ADDR_CTRL(arg)	set_tagged_addr_ctrl(current, arg)
#define GET_TAGGED_ADDR_CTRL()		get_tagged_addr_ctrl(current)

void start_thread(struct pt_regs *regs, unsigned long pc, unsigned long sp);
unsigned long __get_wchan(struct task_struct *p);

#endif

#endif
