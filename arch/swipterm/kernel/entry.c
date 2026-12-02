// SPDX-License-Identifier: GPL-2.0-only
#include <linux/irqflags.h>
#include <linux/ptrace.h>
#include <linux/resume_user_mode.h>
#include <linux/sched.h>
#include <linux/sched/task_stack.h>
#include <linux/uprobes.h>

#include <asm/el0.h>
#include <asm/irq.h>
#include <asm/thread_info.h>

static void exit_to_user_mode_prepare(struct pt_regs *regs)
{
	unsigned long flags;

	local_irq_disable();

	while ((flags = read_thread_flags()) & _TIF_WORK_MASK) {
		local_irq_enable();

		if (flags & _TIF_NEED_RESCHED)
			schedule();

		if (flags & _TIF_UPROBE)
			uprobe_notify_resume(regs);

		if (flags & (_TIF_SIGPENDING | _TIF_NOTIFY_SIGNAL))
			do_signal(regs);

		if (flags & _TIF_NOTIFY_RESUME)
			resume_user_mode_work(regs);

		local_irq_disable();
	}

	lockdep_sys_exit();
}

void el0_save_current(void)
{
	struct thread_user *user = &current->thread.user;
	unsigned long flags;

	local_irq_save(flags);
	if (user->live)
		swipterm_host_el0_save(&user->state);
	local_irq_restore(flags);
}

void el0_release_current(void)
{
	struct thread_user *user = &current->thread.user;
	unsigned long flags;

	local_irq_save(flags);
	if (user->live) {
		swipterm_host_el0_save(&user->state);
		user->live = false;
	}
	local_irq_restore(flags);
}

void el0_switch_out(struct task_struct *prev)
{
	struct thread_user *user = &prev->thread.user;

	if (user->live) {
		swipterm_host_el0_save(&user->state);
		user->live = false;
	}
}

void __noreturn el0_loop(void)
{
	struct pt_regs *regs = current_pt_regs();
	struct thread_user *user = &current->thread.user;

	for (;;) {
		struct el0_exit exit;
		u32 reason;

		exit_to_user_mode_prepare(regs);

		if (unlikely(test_thread_flag(TIF_SINGLESTEP) &&
			     !(regs->pstate & PSTATE_SS))) {
			local_irq_enable();
			do_el0_softstep(regs);
			continue;
		}

		if (!user->live) {
			swipterm_host_el0_load(&user->state);
			user->live = true;
		}

		reason = swipterm_host_el0_run(&regs->user_regs, &exit);
		forget_syscall(regs);

		if (reason & (EL0_EXIT_INTERRUPT | EL0_EXIT_STOP))
			swipterm_do_irq(regs);

		if (reason & EL0_EXIT_TRAP) {
			local_irq_enable();
			do_el0_sync(regs, &exit);
		}
	}
}
