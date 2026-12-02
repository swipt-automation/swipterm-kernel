// SPDX-License-Identifier: GPL-2.0-only
#include <linux/nospec.h>
#include <linux/ptrace.h>
#include <linux/randomize_kstack.h>
#include <linux/syscalls.h>

#include <asm/syscall.h>
#include <asm/thread_info.h>
#include <asm/unistd.h>

long sys_ni_syscall(void);

static void invoke_syscall(struct pt_regs *regs, unsigned int scno)
{
	long ret;

	add_random_kstack_offset();

	if (scno < __NR_syscalls)
		ret = sys_call_table[array_index_nospec(scno, __NR_syscalls)](regs);
	else
		ret = sys_ni_syscall();

	syscall_set_return_value(current, regs, 0, ret);
	choose_random_kstack_offset(get_random_u16());
}

static inline bool has_syscall_work(unsigned long flags)
{
	return unlikely(flags & _TIF_SYSCALL_WORK);
}

void do_el0_svc(struct pt_regs *regs)
{
	unsigned long flags = read_thread_flags();
	int scno = regs->regs[8];

	regs->orig_x0 = regs->regs[0];
	regs->syscallno = scno;

	if (has_syscall_work(flags)) {
		if (scno == NO_SYSCALL)
			syscall_set_return_value(current, regs, -ENOSYS, 0);
		scno = syscall_trace_enter(regs);
		if (scno == NO_SYSCALL)
			goto trace_exit;
	}

	invoke_syscall(regs, scno);

	if (!has_syscall_work(flags) && !IS_ENABLED(CONFIG_DEBUG_RSEQ)) {
		flags = read_thread_flags();
		if (!has_syscall_work(flags) && !(flags & _TIF_SINGLESTEP))
			return;
	}

trace_exit:
	syscall_trace_exit(regs);
}
