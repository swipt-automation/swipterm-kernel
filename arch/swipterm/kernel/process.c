// SPDX-License-Identifier: GPL-2.0-only
#include <linux/cpu.h>
#include <linux/elf-randomize.h>
#include <linux/mm.h>
#include <linux/personality.h>
#include <linux/prctl.h>
#include <linux/ptrace.h>
#include <linux/random.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/task.h>
#include <linux/sched/task_stack.h>
#include <linux/sysctl.h>

#include <asm/el0.h>
#include <asm/exec.h>
#include <asm/host.h>
#include <asm/processor.h>
#include <asm/switch_to.h>

asmlinkage void ret_from_fork(void);
struct task_struct *__swipterm_switch(struct task_struct *prev,
				      struct task_struct *next);

void (*pm_power_off)(void) = machine_halt;
EXPORT_SYMBOL(pm_power_off);

struct task_struct *__switch_to(struct task_struct *prev,
				struct task_struct *next)
{
	struct thread_info *from = task_thread_info(prev);
	struct thread_info *to = task_thread_info(next);

	el0_switch_out(prev);
	to->irq = from->irq;
	to->cpu_offset = from->cpu_offset;
	return __swipterm_switch(prev, next);
}

int arch_dup_task_struct(struct task_struct *dst, struct task_struct *src)
{
	if (src == current)
		el0_save_current();
	*dst = *src;
	dst->thread.user.live = false;
	return 0;
}

int copy_thread(struct task_struct *p, const struct kernel_clone_args *args)
{
	struct pt_regs *regs = task_pt_regs(p);

	memset(&p->thread.ctx, 0, sizeof(p->thread.ctx));

	if (args->fn) {
		memset(regs, 0, sizeof(*regs));
		p->thread.ctx.x19_x27[0] = (unsigned long)args->fn;
		p->thread.ctx.x19_x27[1] = (unsigned long)args->fn_arg;
	} else {
		*regs = *current_pt_regs();
		regs->regs[0] = 0;
		if (args->stack)
			regs->sp = args->stack;
		if (args->flags & CLONE_SETTLS)
			p->thread.user.state.tpidr_el0 = args->tls;
	}

	p->thread.ctx.pc = (unsigned long)ret_from_fork;
	p->thread.ctx.sp = (unsigned long)regs;
	return 0;
}

void flush_thread(void)
{
	el0_release_current();
	memset(&current->thread.user, 0, sizeof(current->thread.user));
	clear_thread_flag(TIF_TAGGED_ADDR);
}

void start_thread(struct pt_regs *regs, unsigned long pc, unsigned long sp)
{
	s32 previous_syscall = regs->syscallno;

	memset(regs, 0, sizeof(*regs));
	regs->syscallno = previous_syscall;
	regs->pc = pc;
	regs->sp = sp;
	regs->pstate = PSR_MODE_EL0t;
}

static unsigned int tagged_addr_disabled;

long set_tagged_addr_ctrl(struct task_struct *task, unsigned long arg)
{
	if (arg & ~PR_TAGGED_ADDR_ENABLE)
		return -EINVAL;
	if (arg && tagged_addr_disabled)
		return -EINVAL;

	update_ti_thread_flag(task_thread_info(task), TIF_TAGGED_ADDR, arg);
	return 0;
}

long get_tagged_addr_ctrl(struct task_struct *task)
{
	return test_tsk_thread_flag(task, TIF_TAGGED_ADDR) ?
		PR_TAGGED_ADDR_ENABLE : 0;
}

static struct ctl_table tagged_addr_sysctl_table[] = {
	{
		.procname	= "tagged_addr_disabled",
		.mode		= 0644,
		.data		= &tagged_addr_disabled,
		.maxlen		= sizeof(int),
		.proc_handler	= proc_dointvec_minmax,
		.extra1		= SYSCTL_ZERO,
		.extra2		= SYSCTL_ONE,
	},
};

static int __init tagged_addr_init(void)
{
	return register_sysctl("abi", tagged_addr_sysctl_table) ? 0 : -EINVAL;
}
core_initcall(tagged_addr_init);

unsigned long arch_align_stack(unsigned long sp)
{
	if (!(current->personality & ADDR_NO_RANDOMIZE) && randomize_va_space)
		sp -= get_random_u32_below(PAGE_SIZE);
	return sp & ~0xf;
}

void show_regs(struct pt_regs *regs)
{
	int i;

	show_regs_print_info(KERN_DEFAULT);
	printk("pc : %016llx sp : %016llx pstate : %016llx\n",
	       regs->pc, regs->sp, regs->pstate);
	for (i = 0; i < 30; i += 2)
		printk("x%-2d: %016llx x%-2d: %016llx\n",
		       i, regs->regs[i], i + 1, regs->regs[i + 1]);
	printk("x30: %016llx\n", regs->regs[30]);
}

void arch_cpu_idle(void)
{
	swipterm_host_cpu_wait();
}

void machine_halt(void)
{
	swipterm_host_halt();
}

void machine_power_off(void)
{
	do_kernel_power_off();
	swipterm_host_halt();
}

void machine_restart(char *cmd)
{
	do_kernel_restart(cmd);
	swipterm_host_restart();
}
