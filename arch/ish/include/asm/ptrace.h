/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PTRACE_H
#define __ASM_PTRACE_H

#include <linux/bits.h>

#include <uapi/asm/ptrace.h>

#define PSR_IL_BIT		(1 << 20)

#define PSTATE_SS		BIT_ULL(21)

#define NO_SYSCALL		(-1)

#ifndef __ASSEMBLY__
#include <linux/bug.h>
#include <linux/stddef.h>
#include <linux/types.h>

struct pt_regs {
	union {
		struct user_pt_regs user_regs;
		struct {
			u64 regs[31];
			u64 sp;
			u64 pc;
			u64 pstate;
		};
	};
	u64 orig_x0;
	s32 syscallno;
	u32 unused;
};

static_assert(sizeof(struct pt_regs) % 16 == 0);

static inline bool in_syscall(struct pt_regs const *regs)
{
	return regs->syscallno != NO_SYSCALL;
}

static inline void forget_syscall(struct pt_regs *regs)
{
	regs->syscallno = NO_SYSCALL;
}

#define MAX_REG_OFFSET offsetof(struct pt_regs, pstate)

#define arch_has_single_step()	(1)

#define user_mode(regs) \
	(((regs)->pstate & PSR_MODE_MASK) == PSR_MODE_EL0t)

#define interrupts_enabled(regs)	(!((regs)->pstate & PSR_I_BIT))

static inline unsigned long user_stack_pointer(struct pt_regs *regs)
{
	return regs->sp;
}

static inline unsigned long kernel_stack_pointer(struct pt_regs *regs)
{
	return regs->sp;
}

static inline unsigned long regs_return_value(struct pt_regs *regs)
{
	return regs->regs[0];
}

static inline void regs_set_return_value(struct pt_regs *regs, unsigned long rc)
{
	regs->regs[0] = rc;
}

static inline unsigned long regs_get_kernel_argument(struct pt_regs *regs,
						     unsigned int n)
{
	return n < 8 ? regs->regs[n] : 0;
}

static inline unsigned long instruction_pointer(struct pt_regs *regs)
{
	return regs->pc;
}

static inline void instruction_pointer_set(struct pt_regs *regs,
					   unsigned long val)
{
	regs->pc = val;
}

static inline unsigned long frame_pointer(struct pt_regs *regs)
{
	return regs->regs[29];
}

#define procedure_link_pointer(regs)	((regs)->regs[30])

#define profile_pc(regs)		instruction_pointer(regs)

struct task_struct;
int valid_user_regs(struct user_pt_regs *regs, struct task_struct *task);

#endif /* __ASSEMBLY__ */
#endif
