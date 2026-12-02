// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>
#include <linux/ptrace.h>
#include <linux/ratelimit.h>
#include <linux/sched/signal.h>
#include <linux/sched/task_stack.h>
#include <linux/signal.h>
#include <linux/uaccess.h>

#include <asm/el0.h>
#include <asm/esr.h>
#include <asm/syscall.h>

int show_unhandled_signals;

void force_el0_fault(int signo, int code, unsigned long far, unsigned long esr,
		     const char *name)
{
	struct pt_regs *regs = current_pt_regs();

	if (show_unhandled_signals && unhandled_signal(current, signo) &&
	    printk_ratelimit())
		pr_info("%s[%d]: unhandled exception: %s, ESR 0x%016lx, pc %016llx sp %016llx\n",
			current->comm, task_pid_nr(current), name, esr,
			regs->pc, regs->sp);

	if (signo == SIGKILL)
		force_sig(SIGKILL);
	else
		force_sig_fault(signo, code, (void __user *)far);
}

static void el0_die(int signo, int code, unsigned long far, unsigned long esr,
		    const char *name)
{
	current->thread.user.fault_address = 0;
	current->thread.user.fault_code = esr;
	force_el0_fault(signo, code, far, esr, name);
}

void do_el0_undef(struct pt_regs *regs, unsigned long esr)
{
	if (el0_emulate_mrs(regs))
		return;

	el0_die(SIGILL, ILL_ILLOPC, regs->pc, 0, "undefined instruction");
}

static void do_el0_fpe(struct pt_regs *regs, unsigned long esr)
{
	int code = FPE_FLTUNK;

	if (esr & ESR_ELx_FP_EXC_TFV) {
		if (esr & FPEXC_IOF)
			code = FPE_FLTINV;
		else if (esr & FPEXC_DZF)
			code = FPE_FLTDIV;
		else if (esr & FPEXC_OFF)
			code = FPE_FLTOVF;
		else if (esr & FPEXC_UFF)
			code = FPE_FLTUND;
		else if (esr & FPEXC_IXF)
			code = FPE_FLTRES;
	}

	send_sig_fault(SIGFPE, code, (void __user *)regs->pc, current);
}

static void do_el0_mops(struct pt_regs *regs, unsigned long esr)
{
	bool wrong_option = esr & ESR_ELx_MOPS_ISS_WRONG_OPTION;
	bool option_a = esr & ESR_ELx_MOPS_ISS_OPTION_A;
	int dstreg = ESR_ELx_MOPS_ISS_DESTREG(esr);
	int srcreg = ESR_ELx_MOPS_ISS_SRCREG(esr);
	int sizereg = ESR_ELx_MOPS_ISS_SIZEREG(esr);
	unsigned long dst, size;

	dst = regs->regs[dstreg];
	size = regs->regs[sizereg];

	/*
	 * Put the registers back in the original format suitable for a
	 * prologue instruction, using the generic return routine from the
	 * Arm ARM (DDI 0487I.a) rules CNTMJ and MWFQH.
	 */
	if (esr & ESR_ELx_MOPS_ISS_MEM_INST) {
		/* SET* instruction */
		if (option_a ^ wrong_option) {
			/* Format is from Option A; forward set */
			regs->regs[dstreg] = dst + size;
			regs->regs[sizereg] = -size;
		}
	} else {
		/* CPY* instruction */
		unsigned long src = regs->regs[srcreg];
		if (!(option_a ^ wrong_option)) {
			/* Format is from Option B */
			if (regs->pstate & PSR_N_BIT) {
				/* Backward copy */
				regs->regs[dstreg] = dst - size;
				regs->regs[srcreg] = src - size;
			}
		} else {
			/* Format is from Option A */
			if (size & BIT(63)) {
				/* Forward copy */
				regs->regs[dstreg] = dst + size;
				regs->regs[srcreg] = src + size;
				regs->regs[sizereg] = -size;
			}
		}
	}

	if (esr & ESR_ELx_MOPS_ISS_FROM_EPILOGUE)
		regs->pc -= 8;
	else
		regs->pc -= 4;

	user_fastforward_single_step(current);
}

void do_el0_softstep(struct pt_regs *regs)
{
	send_sig_fault(SIGTRAP, TRAP_TRACE, (void __user *)regs->pc, current);
	user_rewind_single_step(current);
}

void do_el0_sync(struct pt_regs *regs, const struct el0_exit *exit)
{
	unsigned long esr = exit->esr;

	switch (ESR_ELx_EC(esr)) {
	case ESR_ELx_EC_SVC64:
		do_el0_svc(regs);
		break;
	case ESR_ELx_EC_DABT_LOW:
	case ESR_ELx_EC_IABT_LOW:
		do_el0_abort(exit->far, esr, regs);
		break;
	case ESR_ELx_EC_FP_EXC64:
		do_el0_fpe(regs, esr);
		break;
	case ESR_ELx_EC_PC_ALIGN:
		el0_die(SIGBUS, BUS_ADRALN, exit->far, esr,
			"SP/PC alignment exception");
		break;
	case ESR_ELx_EC_SP_ALIGN:
		el0_die(SIGBUS, BUS_ADRALN, regs->sp, esr,
			"SP/PC alignment exception");
		break;
	case ESR_ELx_EC_BRK64:
		send_sig_fault(SIGTRAP, TRAP_BRKPT, (void __user *)regs->pc,
			       current);
		break;
	case ESR_ELx_EC_SOFTSTP_LOW:
		do_el0_softstep(regs);
		break;
	case ESR_ELx_EC_MOPS:
		do_el0_mops(regs, esr);
		break;
	case ESR_ELx_EC_UNKNOWN:
	case ESR_ELx_EC_SYS64:
	case ESR_ELx_EC_WFx:
		do_el0_undef(regs, esr);
		break;
	default:
		el0_die(SIGILL, ILL_ILLOPC, regs->pc, esr,
			"bad EL0 synchronous exception");
	}
}
