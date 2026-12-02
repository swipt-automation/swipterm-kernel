// SPDX-License-Identifier: GPL-2.0-only
#include <linux/hugetlb.h>
#include <linux/mm.h>
#include <linux/perf_event.h>
#include <linux/sched/signal.h>
#include <linux/uaccess.h>

#include <asm/el0.h>
#include <asm/esr.h>

static void set_thread_esr(unsigned long addr, unsigned long esr)
{
	if (addr >= TASK_SIZE) {
		switch (ESR_ELx_EC(esr)) {
		case ESR_ELx_EC_DABT_LOW:
			esr &= ESR_ELx_EC_MASK | ESR_ELx_IL | ESR_ELx_CM |
			       ESR_ELx_WNR;
			esr |= ESR_ELx_FSC_FAULT;
			break;
		case ESR_ELx_EC_IABT_LOW:
			esr &= ESR_ELx_EC_MASK | ESR_ELx_IL;
			esr |= ESR_ELx_FSC_FAULT;
			break;
		}
	}

	current->thread.user.fault_address = addr;
	current->thread.user.fault_code = esr;
}

static void do_page_fault(unsigned long far, unsigned long esr,
			  struct pt_regs *regs)
{
	unsigned long addr = untagged_addr(far);
	struct mm_struct *mm = current->mm;
	unsigned int mm_flags = FAULT_FLAG_DEFAULT | FAULT_FLAG_USER;
	struct vm_area_struct *vma;
	unsigned long vm_flags;
	int si_code = SEGV_MAPERR;
	vm_fault_t fault = 0;

	if (addr >= TASK_SIZE)
		goto bad_area;

	if (ESR_ELx_EC(esr) == ESR_ELx_EC_IABT_LOW) {
		vm_flags = VM_EXEC;
		mm_flags |= FAULT_FLAG_INSTRUCTION;
	} else if ((esr & ESR_ELx_WNR) && !(esr & ESR_ELx_CM)) {
		vm_flags = VM_WRITE;
		mm_flags |= FAULT_FLAG_WRITE;
	} else {
		vm_flags = VM_READ | VM_WRITE | VM_EXEC;
	}

	perf_sw_event(PERF_COUNT_SW_PAGE_FAULTS, 1, regs, addr);

	vma = lock_vma_under_rcu(mm, addr);
	if (!vma)
		goto retry;

	if (!(vma->vm_flags & vm_flags)) {
		vma_end_read(vma);
		count_vm_vma_lock_event(VMA_LOCK_SUCCESS);
		si_code = SEGV_ACCERR;
		goto bad_area;
	}

	fault = handle_mm_fault(vma, addr, mm_flags | FAULT_FLAG_VMA_LOCK, regs);
	if (!(fault & (VM_FAULT_RETRY | VM_FAULT_COMPLETED)))
		vma_end_read(vma);

	if (!(fault & VM_FAULT_RETRY)) {
		count_vm_vma_lock_event(VMA_LOCK_SUCCESS);
		goto done;
	}
	count_vm_vma_lock_event(VMA_LOCK_RETRY);
	if (fault & VM_FAULT_MAJOR)
		mm_flags |= FAULT_FLAG_TRIED;

	if (fault_signal_pending(fault, regs))
		return;

retry:
	vma = lock_mm_and_find_vma(mm, addr, regs);
	if (unlikely(!vma)) {
		fault = 0;
		si_code = SEGV_MAPERR;
		goto bad_area;
	}

	if (!(vma->vm_flags & vm_flags)) {
		mmap_read_unlock(mm);
		fault = 0;
		si_code = SEGV_ACCERR;
		goto bad_area;
	}

	fault = handle_mm_fault(vma, addr, mm_flags, regs);

	if (fault_signal_pending(fault, regs))
		return;

	if (fault & VM_FAULT_COMPLETED)
		return;

	if (fault & VM_FAULT_RETRY) {
		mm_flags |= FAULT_FLAG_TRIED;
		goto retry;
	}
	mmap_read_unlock(mm);

done:
	if (likely(!(fault & VM_FAULT_ERROR)))
		return;

	si_code = SEGV_MAPERR;
bad_area:
	if (fault & VM_FAULT_OOM) {
		pagefault_out_of_memory();
		return;
	}

	set_thread_esr(addr, esr);
	if (fault & VM_FAULT_SIGBUS) {
		force_el0_fault(SIGBUS, BUS_ADRERR, far, esr, "page fault");
	} else if (fault & (VM_FAULT_HWPOISON_LARGE | VM_FAULT_HWPOISON)) {
		unsigned int lsb = PAGE_SHIFT;

		if (fault & VM_FAULT_HWPOISON_LARGE)
			lsb = hstate_index_to_shift(VM_FAULT_GET_HINDEX(fault));
		force_sig_mceerr(BUS_MCEERR_AR, (void __user *)far, lsb);
	} else {
		force_el0_fault(SIGSEGV, si_code, far, esr, "page fault");
	}
}

void do_el0_abort(unsigned long far, unsigned long esr, struct pt_regs *regs)
{
	unsigned long addr = untagged_addr(far);
	int signo = SIGKILL;
	int code = SI_KERNEL;

	switch (esr & ESR_ELx_FSC) {
	case 0x04 ... 0x0f:
	case 0x2b:
		do_page_fault(far, esr, regs);
		return;
	case 0x21:
		set_thread_esr(addr, esr);
		force_el0_fault(SIGBUS, BUS_ADRALN, far, esr, "alignment fault");
		return;
	case 0x10:
	case 0x18:
		addr = esr & ESR_ELx_FnV ? 0 : addr;
		fallthrough;
	case 0x35:
		signo = SIGBUS;
		code = BUS_OBJERR;
		break;
	}

	current->thread.user.fault_address = 0;
	current->thread.user.fault_code = esr;
	force_el0_fault(signo, code, addr, esr, "memory abort");
}

int uaccess_fault(unsigned long addr, bool write)
{
	unsigned int mm_flags = FAULT_FLAG_DEFAULT;
	unsigned long vm_flags = VM_READ | VM_WRITE | VM_EXEC;
	struct mm_struct *mm = current->mm;
	struct vm_area_struct *vma;
	vm_fault_t fault;

	if (faulthandler_disabled() || !mm || addr >= TASK_SIZE_MAX)
		return -EFAULT;

	if (write) {
		vm_flags = VM_WRITE;
		mm_flags |= FAULT_FLAG_WRITE;
	}

	perf_sw_event(PERF_COUNT_SW_PAGE_FAULTS, 1, NULL, addr);

	for (;;) {
		vma = lock_mm_and_find_vma(mm, addr, NULL);
		if (!vma)
			return -EFAULT;

		if ((vma->vm_flags & (VM_IO | VM_PFNMAP)) ||
		    !(vma->vm_flags & vm_flags)) {
			mmap_read_unlock(mm);
			return -EFAULT;
		}

		fault = handle_mm_fault(vma, addr, mm_flags, NULL);

		if (fault & VM_FAULT_COMPLETED)
			return 0;

		if (!(fault & VM_FAULT_RETRY))
			break;

		if (fatal_signal_pending(current))
			return -EFAULT;
		mm_flags |= FAULT_FLAG_TRIED;
	}

	mmap_read_unlock(mm);
	return fault & VM_FAULT_ERROR ? -EFAULT : 0;
}
