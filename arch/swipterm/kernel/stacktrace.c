// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kallsyms.h>
#include <linux/sched.h>
#include <linux/sched/debug.h>
#include <linux/sched/task_stack.h>
#include <linux/stacktrace.h>

#include <asm/irq.h>

static void walk_frames(struct task_struct *tsk, unsigned long fp,
			bool (*fn)(void *, unsigned long), void *cookie)
{
	unsigned long task_low = (unsigned long)task_stack_page(tsk);
	unsigned long task_high = task_low + THREAD_SIZE - 16;
	unsigned long low = task_low, high = task_high;
	bool in_irq = tsk == current && swipterm_on_irq_stack(fp, &low, &high);

	while (fp >= low && fp <= high && !(fp & 0xf)) {
		unsigned long next = READ_ONCE_NOCHECK(*(unsigned long *)fp);
		unsigned long pc = READ_ONCE_NOCHECK(*(unsigned long *)(fp + 8));

		if (!pc || !fn(cookie, pc))
			break;
		if (in_irq && next >= task_low && next <= task_high) {
			in_irq = false;
			low = task_low;
			high = task_high;
		} else if (next <= fp) {
			break;
		}
		fp = next;
	}
}

void arch_stack_walk(stack_trace_consume_fn consume, void *cookie,
		     struct task_struct *task, struct pt_regs *regs)
{
	unsigned long fp;

	if (regs)
		fp = regs->regs[29];
	else if (task == current)
		fp = (unsigned long)__builtin_frame_address(0);
	else
		fp = task->thread.ctx.fp;
	walk_frames(task, fp, consume, cookie);
}

static bool print_entry(void *loglvl, unsigned long pc)
{
	printk("%s %pSb\n", (const char *)loglvl, (void *)pc);
	return true;
}

void show_stack(struct task_struct *tsk, unsigned long *sp, const char *loglvl)
{
	if (!tsk)
		tsk = current;
	if (!try_get_task_stack(tsk))
		return;
	printk("%sCall trace:\n", loglvl);
	arch_stack_walk(print_entry, (void *)loglvl, tsk, NULL);
	put_task_stack(tsk);
}

static bool find_wchan(void *cookie, unsigned long pc)
{
	if (in_sched_functions(pc))
		return true;
	*(unsigned long *)cookie = pc;
	return false;
}

unsigned long __get_wchan(struct task_struct *p)
{
	unsigned long pc = 0;

	if (!try_get_task_stack(p))
		return 0;
	arch_stack_walk(find_wchan, &pc, p, NULL);
	put_task_stack(p);
	return pc;
}
