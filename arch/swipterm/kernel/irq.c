// SPDX-License-Identifier: GPL-2.0-only
#include <linux/hardirq.h>
#include <linux/init.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/irqdomain.h>
#include <linux/of.h>
#include <linux/percpu.h>
#include <linux/sched/task_stack.h>

#include <asm/host.h>
#include <asm/irq.h>
#include <asm/irq_regs.h>
#include <asm/setup.h>
#include <asm/softirq_stack.h>

#define NR_LINES	64

void call_on_stack(void *arg, void (*func)(void *arg), void *stack);

static DEFINE_PER_CPU_ALIGNED(u8 [THREAD_SIZE], irq_stack) __aligned(16);
static DEFINE_PER_CPU(bool, irq_stack_busy);

static struct irq_domain *line_domain;

bool swipterm_on_irq_stack(unsigned long sp, unsigned long *low,
			   unsigned long *high)
{
	unsigned long base = (unsigned long)raw_cpu_ptr(irq_stack);
	unsigned long top = base + THREAD_SIZE - 16;

	if (sp < base || sp > top)
		return false;
	*low = base;
	*high = top;
	return true;
}

static void run_on_irq_stack(void *arg, void (*func)(void *))
{
	if (__this_cpu_read(irq_stack_busy)) {
		func(arg);
		return;
	}

	__this_cpu_write(irq_stack_busy, true);
	call_on_stack(arg, func, this_cpu_ptr(irq_stack) + THREAD_SIZE);
	__this_cpu_write(irq_stack_busy, false);
}

static void handle_lines(void)
{
	unsigned long lines = xchg(&boot_params.irq->cpu[smp_processor_id()].lines, 0);
	unsigned int line;

	for_each_set_bit(line, &lines, NR_LINES)
		generic_handle_domain_irq(line_domain, line);
}

static void handle_pending(void *arg)
{
	u32 pending;

	irq_enter();
	while ((pending = xchg(&current_thread_info()->irq->pending, 0))) {
		if (pending & SWIPTERM_IRQ_POLL)
			swipterm_host_irq_poll();
		if (pending & SWIPTERM_IRQ_TIMER)
			swipterm_timer_interrupt();
		if (pending & SWIPTERM_IRQ_IPI)
			swipterm_ipi_interrupt();
		if (pending & SWIPTERM_IRQ_DEVICE)
			handle_lines();
	}
	irq_exit();
}

void swipterm_do_irq(struct pt_regs *regs)
{
	struct pt_regs *old = set_irq_regs(regs);

	run_on_irq_stack(NULL, handle_pending);
	set_irq_regs(old);
}

asmlinkage void swipterm_deliver_irq(struct pt_regs *regs)
{
	do {
		arch_local_irq_disable();
		trace_hardirqs_off();
		swipterm_do_irq(regs);
		if (IS_ENABLED(CONFIG_PREEMPTION) && !preempt_count() &&
		    need_resched())
			preempt_schedule_irq();
		trace_hardirqs_on();
		WRITE_ONCE(current_thread_info()->irq->enabled, 1);
		asm volatile("dmb ish" : : : "memory");
	} while (READ_ONCE(current_thread_info()->irq->pending));
}

/* Interrupts taken in the kernel happen where interrupts become enabled. */
void swipterm_kernel_irq_replay(void)
{
	struct pt_regs regs = {
		.pc = _RET_IP_,
		.sp = current_stack_pointer,
		.pstate = PSR_MODE_EL1h,
		.syscallno = NO_SYSCALL,
	};

	regs.regs[29] = (unsigned long)__builtin_frame_address(0);
	swipterm_deliver_irq(&regs);
}
EXPORT_SYMBOL(swipterm_kernel_irq_replay);

#ifdef CONFIG_SOFTIRQ_ON_OWN_STACK
static void softirq_on_stack(void *unused)
{
	__do_softirq();
}

void do_softirq_own_stack(void)
{
	run_on_irq_stack(NULL, softirq_on_stack);
}
#endif

static void line_mask(struct irq_data *d)
{
	swipterm_host_irq_unmask(d->hwirq, false);
}

static void line_unmask(struct irq_data *d)
{
	swipterm_host_irq_unmask(d->hwirq, true);
}

static void line_eoi(struct irq_data *d)
{
	swipterm_host_irq_eoi(d->hwirq);
}

static int line_set_affinity(struct irq_data *d, const struct cpumask *mask,
			     bool force)
{
	unsigned int cpu = cpumask_any_and(mask, cpu_online_mask);

	if (cpu >= nr_cpu_ids)
		return -EINVAL;
	swipterm_host_irq_set_target(d->hwirq, cpu);
	irq_data_update_effective_affinity(d, cpumask_of(cpu));
	return IRQ_SET_MASK_OK_DONE;
}

static struct irq_chip line_chip = {
	.name			= "swipterm",
	.irq_mask		= line_mask,
	.irq_unmask		= line_unmask,
	.irq_eoi		= line_eoi,
	.irq_set_affinity	= line_set_affinity,
	.flags			= IRQCHIP_SKIP_SET_WAKE,
};

static int line_map(struct irq_domain *domain, unsigned int irq,
		    irq_hw_number_t hwirq)
{
	irq_set_chip_and_handler(irq, &line_chip, handle_fasteoi_irq);
	irq_set_status_flags(irq, IRQ_LEVEL);
	irq_set_probe(irq);
	return 0;
}

/* GICv2 cells: 0 for an SPI, its number, trigger flags. */
static int line_xlate(struct irq_domain *domain, struct device_node *node,
		      const u32 *cells, unsigned int size,
		      unsigned long *hwirq, unsigned int *type)
{
	if (size != 3 || cells[0] != 0 || cells[1] >= NR_LINES)
		return -EINVAL;
	*hwirq = cells[1];
	*type = IRQ_TYPE_LEVEL_HIGH;
	return 0;
}

static const struct irq_domain_ops line_domain_ops = {
	.map	= line_map,
	.xlate	= line_xlate,
};

void __init init_IRQ(void)
{
	struct device_node *node;

	node = of_find_compatible_node(NULL, NULL, "arm,cortex-a15-gic");
	line_domain = irq_domain_add_linear(node, NR_LINES, &line_domain_ops,
					    NULL);
	if (!line_domain)
		panic("Failed to create the interrupt domain\n");
}
