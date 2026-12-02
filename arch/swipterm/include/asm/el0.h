/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_EL0_H
#define __ASM_EL0_H

#include <linux/types.h>
#include <asm/ptrace.h>

struct el0_state {
	struct user_fpsimd_state fpsimd;
	u64 tpidr_el0;
	u64 tpidrro_el0;
};

struct task_struct;

struct thread_user {
	struct el0_state state;
	u64 fault_address;
	u64 fault_code;
	bool live;
};

struct el0_exit {
	u64 esr;
	u64 far;
};

#define EL0_EXIT_TRAP		(1U << 0)
#define EL0_EXIT_INTERRUPT	(1U << 1)
#define EL0_EXIT_STOP		(1U << 2)

u32 swipterm_host_el0_run(struct user_pt_regs *regs, struct el0_exit *exit);
void swipterm_host_el0_load(const struct el0_state *state);
void swipterm_host_el0_save(struct el0_state *state);
u64 swipterm_host_id_register(u32 encoding);

void el0_save_current(void);
void el0_release_current(void);
void el0_switch_out(struct task_struct *prev);

void __noreturn el0_loop(void);

bool el0_emulate_mrs(struct pt_regs *regs);
void do_signal(struct pt_regs *regs);
void do_el0_abort(unsigned long far, unsigned long esr, struct pt_regs *regs);
void do_el0_undef(struct pt_regs *regs, unsigned long esr);
void do_el0_softstep(struct pt_regs *regs);
void do_el0_sync(struct pt_regs *regs, const struct el0_exit *exit);
void force_el0_fault(int signo, int code, unsigned long far, unsigned long esr,
		     const char *name);

void user_rewind_single_step(struct task_struct *task);
void user_fastforward_single_step(struct task_struct *task);

#endif
