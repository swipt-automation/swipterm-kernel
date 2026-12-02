// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>
#include <linux/mmu_context.h>
#include <linux/percpu.h>
#include <linux/smp.h>

#include <asm/host.h>
#include <asm/tlbflush.h>

#define NR_ASIDS		64
#define FLUSH_RANGE_MAX		(64 * PAGE_SIZE)

struct tlb_slot {
	u64 ctx_id;
	u64 tlb_gen;
};

/* ASIDs are private to a CPU; slot n uses ASID n + 1, ASID 0 is init_mm's. */
struct tlb_state {
	struct mm_struct *loaded_mm;
	unsigned int slot;
	unsigned int next_slot;
	struct tlb_slot slots[NR_ASIDS];
};

struct flush_info {
	struct mm_struct *mm;
	unsigned long start;
	unsigned long end;
	u64 gen;
};

static DEFINE_PER_CPU(struct tlb_state, tlb_state) = {
	.loaded_mm = &init_mm,
};

atomic64_t swipterm_next_ctx_id = ATOMIC64_INIT(0);

void switch_mm_irqs_off(struct mm_struct *prev, struct mm_struct *next,
			struct task_struct *tsk)
{
	struct tlb_state *state = this_cpu_ptr(&tlb_state);
	struct mm_struct *loaded = state->loaded_mm;
	unsigned int cpu = smp_processor_id(), slot;
	u64 gen;

	if (loaded != next && loaded != &init_mm)
		cpumask_clear_cpu(cpu, mm_cpumask(loaded));

	if (next == &init_mm) {
		if (loaded != next)
			swipterm_host_set_ttbr0(page_to_phys(ZERO_PAGE(0)), 0);
		state->loaded_mm = next;
		smp_mb();
		return;
	}

	/* Pairs with atomic64_inc_return() in flush_mm_range(). */
	cpumask_set_cpu(cpu, mm_cpumask(next));
	smp_mb();
	gen = atomic64_read(&next->context.tlb_gen);

	for (slot = 0; slot < NR_ASIDS; slot++)
		if (state->slots[slot].ctx_id == next->context.ctx_id)
			break;

	if (slot == NR_ASIDS) {
		slot = state->next_slot;
		state->next_slot = (slot + 1) % NR_ASIDS;
		state->slots[slot].ctx_id = next->context.ctx_id;
		swipterm_host_tlb_flush_asid(slot + 1);
	} else if (state->slots[slot].tlb_gen != gen) {
		swipterm_host_tlb_flush_asid(slot + 1);
	}
	state->slots[slot].tlb_gen = gen;

	if (loaded != next || state->slot != slot)
		swipterm_host_set_ttbr0(__pa(next->pgd), slot + 1);
	state->slot = slot;
	state->loaded_mm = next;
}

void switch_mm(struct mm_struct *prev, struct mm_struct *next,
	       struct task_struct *tsk)
{
	unsigned long flags;

	local_irq_save(flags);
	switch_mm_irqs_off(prev, next, tsk);
	local_irq_restore(flags);
}

/* A lazy CPU never enters EL0; switch_mm_irqs_off() catches up by tlb_gen. */
void enter_lazy_tlb(struct mm_struct *mm, struct task_struct *tsk)
{
	struct mm_struct *loaded = this_cpu_read(tlb_state.loaded_mm);

	if (loaded != &init_mm)
		cpumask_clear_cpu(smp_processor_id(), mm_cpumask(loaded));
}

static void flush_local(void *data)
{
	struct flush_info *info = data;
	struct tlb_state *state = this_cpu_ptr(&tlb_state);
	struct tlb_slot *slot = &state->slots[state->slot];
	u64 gen;

	if (state->loaded_mm != info->mm)
		return;

	gen = atomic64_read(&info->mm->context.tlb_gen);
	if (slot->tlb_gen == gen)
		return;

	if (info->gen == slot->tlb_gen + 1 && info->gen == gen &&
	    info->end - info->start <= FLUSH_RANGE_MAX)
		swipterm_host_tlb_flush_range(state->slot + 1, info->start,
					      info->end - info->start);
	else
		swipterm_host_tlb_flush_asid(state->slot + 1);
	slot->tlb_gen = gen;
}

static void flush_mm_range(struct mm_struct *mm, unsigned long start,
			   unsigned long end)
{
	struct flush_info info = {
		.mm = mm,
		.start = start & PAGE_MASK,
		.end = end,
	};

	info.gen = atomic64_inc_return(&mm->context.tlb_gen);
	on_each_cpu_mask(mm_cpumask(mm), flush_local, &info, true);
}

void flush_tlb_mm(struct mm_struct *mm)
{
	flush_mm_range(mm, 0, TASK_SIZE);
}

void flush_tlb_range(struct vm_area_struct *vma, unsigned long start,
		     unsigned long end)
{
	flush_mm_range(vma->vm_mm, start, end);
}

void flush_tlb_page(struct vm_area_struct *vma, unsigned long addr)
{
	addr &= PAGE_MASK;
	flush_mm_range(vma->vm_mm, addr, addr + PAGE_SIZE);
}

static void flush_all_local(void *unused)
{
	swipterm_host_tlb_flush_all();
}

void flush_tlb_all(void)
{
	on_each_cpu(flush_all_local, NULL, true);
}
