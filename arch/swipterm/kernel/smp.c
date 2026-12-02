// SPDX-License-Identifier: GPL-2.0-only
#include <linux/cpu.h>
#include <linux/init.h>
#include <linux/irq_work.h>
#include <linux/mm.h>
#include <linux/mmu_context.h>
#include <linux/profile.h>
#include <linux/sched/hotplug.h>
#include <linux/sched/mm.h>
#include <linux/sched/task_stack.h>
#include <linux/smp.h>

#include <asm/host.h>
#include <asm/irq.h>
#include <asm/setup.h>

enum ipi_type {
	IPI_RESCHEDULE,
	IPI_CALL_FUNC,
	IPI_CPU_STOP,
	IPI_IRQ_WORK,
};

static DEFINE_PER_CPU(unsigned long, ipi_bits);

void swipterm_secondary_entry(void *idle);

static u32 *cpu_pending(unsigned int cpu)
{
	return &boot_params.irq->cpu[cpu].pending;
}

static void send_ipi(unsigned int cpu, enum ipi_type type)
{
	set_bit(type, per_cpu_ptr(&ipi_bits, cpu));
	smp_mb__after_atomic();
	arch_atomic_or(SWIPTERM_IRQ_IPI, (atomic_t *)cpu_pending(cpu));
	smp_mb__after_atomic();
	if (cpu != raw_smp_processor_id())
		swipterm_host_cpu_kick(cpu);
}

void swipterm_ipi_interrupt(void)
{
	unsigned long bits = xchg(this_cpu_ptr(&ipi_bits), 0);

	if (bits & BIT(IPI_RESCHEDULE))
		scheduler_ipi();
	if (bits & BIT(IPI_CALL_FUNC))
		generic_smp_call_function_interrupt();
	if (bits & BIT(IPI_IRQ_WORK))
		irq_work_run();
	if (bits & BIT(IPI_CPU_STOP)) {
		set_cpu_online(smp_processor_id(), false);
		swipterm_host_cpu_exit();
	}
}

void arch_smp_send_reschedule(int cpu)
{
	send_ipi(cpu, IPI_RESCHEDULE);
}
EXPORT_SYMBOL_GPL(arch_smp_send_reschedule);

void arch_send_call_function_single_ipi(int cpu)
{
	send_ipi(cpu, IPI_CALL_FUNC);
}

void arch_send_call_function_ipi_mask(const struct cpumask *mask)
{
	unsigned int cpu;

	for_each_cpu(cpu, mask)
		send_ipi(cpu, IPI_CALL_FUNC);
}

#ifdef CONFIG_IRQ_WORK
void arch_irq_work_raise(void)
{
	send_ipi(smp_processor_id(), IPI_IRQ_WORK);
	swipterm_irq_poll();
}
#endif

void smp_send_stop(void)
{
	unsigned int cpu;

	for_each_online_cpu(cpu)
		if (cpu != smp_processor_id())
			send_ipi(cpu, IPI_CPU_STOP);
}

void __init smp_prepare_boot_cpu(void)
{
	task_thread_info(&init_task)->cpu_offset = per_cpu_offset(0);
}

void __init smp_init_cpus(void)
{
	unsigned int cpu;

	for (cpu = 0; cpu < min_t(u32, boot_params.cpu_count, NR_CPUS); cpu++)
		set_cpu_possible(cpu, true);
}

void __init smp_prepare_cpus(unsigned int max_cpus)
{
	unsigned int cpu;

	for_each_possible_cpu(cpu)
		if (cpu < max_cpus)
			set_cpu_present(cpu, true);
}

int __cpu_up(unsigned int cpu, struct task_struct *idle)
{
	struct thread_info *ti = task_thread_info(idle);
	int ret;

	ti->cpu = cpu;
	ti->cpu_offset = per_cpu_offset(cpu);
	boot_params.irq->cpu[cpu].enabled = 0;
	ti->irq = &boot_params.irq->cpu[cpu];

	ret = swipterm_host_cpu_start(cpu, swipterm_secondary_entry,
				      task_pt_regs(idle), idle);
	if (ret)
		return ret;

	while (!cpu_online(cpu))
		cpu_relax();
	return 0;
}

asmlinkage void __noreturn swipterm_secondary_start(void)
{
	unsigned int cpu = raw_smp_processor_id();

	mmgrab(&init_mm);
	current->active_mm = &init_mm;

	rcutree_report_cpu_starting(cpu);
	trace_hardirqs_off();
	swipterm_timer_cpu_init();
	notify_cpu_starting(cpu);
	set_cpu_online(cpu, true);
	local_irq_enable();
	cpu_startup_entry(CPUHP_AP_ONLINE_IDLE);
	BUG();
}

void __init smp_cpus_done(unsigned int max_cpus)
{
}
