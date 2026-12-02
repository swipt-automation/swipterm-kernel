// SPDX-License-Identifier: GPL-2.0-only
#include <linux/mm.h>
#include <linux/rseq.h>
#include <linux/signal.h>
#include <linux/sizes.h>
#include <linux/syscalls.h>
#include <linux/uaccess.h>

#include <asm/el0.h>
#include <asm/elf.h>
#include <asm/syscall.h>
#include <asm/ucontext.h>
#include <asm/unistd.h>
#include <asm/vdso.h>

struct rt_sigframe {
	struct siginfo info;
	struct ucontext uc;
};

struct frame_record {
	u64 fp;
	u64 lr;
};

#define TERMINATOR_SIZE	round_up(sizeof(struct _aarch64_ctx), 16)
#define SIGFRAME_MAXSZ	SZ_256K

static_assert(offsetof(struct sigcontext, sp) - offsetof(struct sigcontext, regs) ==
	      offsetof(struct user_pt_regs, sp));
static_assert(offsetof(struct sigcontext, pc) - offsetof(struct sigcontext, regs) ==
	      offsetof(struct user_pt_regs, pc));
static_assert(offsetof(struct sigcontext, pstate) - offsetof(struct sigcontext, regs) ==
	      offsetof(struct user_pt_regs, pstate));
static_assert(sizeof(struct fpsimd_context) + sizeof(struct esr_context) +
	      TERMINATOR_SIZE <= sizeof_field(struct sigcontext, __reserved));

static int preserve_fpsimd_context(struct fpsimd_context __user *ctx)
{
	struct user_fpsimd_state const *fpsimd = &current->thread.user.state.fpsimd;
	int err;

	err = __copy_to_user(ctx->vregs, fpsimd->vregs, sizeof(fpsimd->vregs));
	err |= __put_user(fpsimd->fpsr, &ctx->fpsr);
	err |= __put_user(fpsimd->fpcr, &ctx->fpcr);
	err |= __put_user(FPSIMD_MAGIC, &ctx->head.magic);
	err |= __put_user(sizeof(struct fpsimd_context), &ctx->head.size);

	return err ? -EFAULT : 0;
}

static int restore_fpsimd_context(struct fpsimd_context __user *ctx, u32 size)
{
	struct user_fpsimd_state fpsimd = {};
	int err;

	if (size != sizeof(struct fpsimd_context))
		return -EINVAL;

	err = __copy_from_user(fpsimd.vregs, ctx->vregs, sizeof(fpsimd.vregs));
	err |= __get_user(fpsimd.fpsr, &ctx->fpsr);
	err |= __get_user(fpsimd.fpcr, &ctx->fpcr);
	if (err)
		return -EFAULT;

	el0_release_current();
	current->thread.user.state.fpsimd = fpsimd;
	return 0;
}

static int parse_user_sigframe(struct rt_sigframe __user *sf,
			       struct fpsimd_context __user **fpsimd,
			       u32 *fpsimd_size)
{
	struct sigcontext __user *const sc = &sf->uc.uc_mcontext;
	char __user *base = (char __user *)&sc->__reserved;
	char const __user *const sfp = (char const __user *)sf;
	size_t limit = sizeof(sc->__reserved);
	bool have_extra_context = false;
	size_t offset = 0;

	*fpsimd = NULL;

	if (!IS_ALIGNED((unsigned long)base, 16))
		return -EINVAL;

	while (1) {
		struct extra_context const __user *extra;
		struct _aarch64_ctx __user *head;
		struct _aarch64_ctx terminator;
		char const __user *userp;
		struct _aarch64_ctx ctx;
		u64 extra_datap;
		u32 extra_size;

		if (limit - offset < sizeof(*head))
			return -EINVAL;

		if (!IS_ALIGNED(offset, 16))
			return -EINVAL;

		head = (struct _aarch64_ctx __user *)(base + offset);
		if (__copy_from_user(&ctx, head, sizeof(ctx)))
			return -EFAULT;

		if (limit - offset < ctx.size)
			return -EINVAL;

		switch (ctx.magic) {
		case 0:
			return ctx.size ? -EINVAL : 0;

		case FPSIMD_MAGIC:
			if (*fpsimd)
				return -EINVAL;
			*fpsimd = (struct fpsimd_context __user *)head;
			*fpsimd_size = ctx.size;
			break;

		case ESR_MAGIC:
			break;

		case EXTRA_MAGIC:
			if (have_extra_context || ctx.size < sizeof(*extra))
				return -EINVAL;

			extra = (struct extra_context const __user *)head;
			userp = (char const __user *)head + ctx.size;

			if (__get_user(extra_datap, &extra->datap) ||
			    __get_user(extra_size, &extra->size))
				return -EFAULT;

			if (limit - offset - ctx.size < TERMINATOR_SIZE)
				return -EINVAL;

			if (__copy_from_user(&terminator, userp,
					     sizeof(terminator)))
				return -EFAULT;
			userp += TERMINATOR_SIZE;

			if (terminator.magic || terminator.size)
				return -EINVAL;

			have_extra_context = true;

			base = (__force void __user *)extra_datap;
			if (!IS_ALIGNED((unsigned long)base, 16) ||
			    !IS_ALIGNED(extra_size, 16) || base != userp ||
			    extra_size > sfp + SIGFRAME_MAXSZ - userp)
				return -EINVAL;

			offset = 0;
			limit = extra_size;

			if (!access_ok(base, limit))
				return -EINVAL;

			continue;

		default:
			return -EINVAL;
		}

		if (ctx.size < sizeof(*head))
			return -EINVAL;

		offset += ctx.size;
	}
}

static int restore_sigframe(struct pt_regs *regs,
			    struct rt_sigframe __user *sf)
{
	struct fpsimd_context __user *fpsimd;
	u32 fpsimd_size;
	sigset_t set;
	int err;

	err = __copy_from_user(&set, &sf->uc.uc_sigmask, sizeof(set));
	if (err == 0)
		set_current_blocked(&set);

	err |= __copy_from_user(&regs->user_regs, &sf->uc.uc_mcontext.regs,
				sizeof(regs->user_regs));

	forget_syscall(regs);

	err |= !valid_user_regs(&regs->user_regs, current);
	if (err)
		return -EFAULT;

	err = parse_user_sigframe(sf, &fpsimd, &fpsimd_size);
	if (err)
		return err;
	if (!fpsimd)
		return -EINVAL;

	return restore_fpsimd_context(fpsimd, fpsimd_size);
}

SYSCALL_DEFINE0(rt_sigreturn)
{
	struct pt_regs *regs = current_pt_regs();
	struct rt_sigframe __user *frame;
	int code;

	current->restart_block.fn = do_no_restart_syscall;

	if (regs->sp & 15)
		goto badframe;

	frame = (struct rt_sigframe __user *)regs->sp;

	if (!access_ok(frame, sizeof(*frame)))
		goto badframe;

	if (restore_sigframe(regs, frame))
		goto badframe;

	if (restore_altstack(&frame->uc.uc_stack))
		goto badframe;

	return regs->regs[0];

badframe:
	mmap_read_lock(current->mm);
	code = find_vma(current->mm, untagged_addr(regs->sp)) ?
		SEGV_ACCERR : SEGV_MAPERR;
	mmap_read_unlock(current->mm);
	force_sig_fault(SIGSEGV, code, (void __user *)regs->sp);
	return 0;
}

static int setup_sigframe(struct rt_sigframe __user *sf,
			  struct frame_record __user *next_frame,
			  struct pt_regs *regs, sigset_t *set)
{
	struct thread_user *user = &current->thread.user;
	struct sigcontext __user *sc = &sf->uc.uc_mcontext;
	char __user *ctx = (char __user *)&sc->__reserved;
	struct _aarch64_ctx terminator = {};
	int err = 0;

	err |= __put_user(regs->regs[29], &next_frame->fp);
	err |= __put_user(regs->regs[30], &next_frame->lr);
	err |= __copy_to_user(&sc->regs, &regs->user_regs,
			      sizeof(regs->user_regs));
	err |= __put_user(user->fault_address, &sc->fault_address);
	err |= __copy_to_user(&sf->uc.uc_sigmask, set, sizeof(*set));

	err |= preserve_fpsimd_context((struct fpsimd_context __user *)ctx);
	ctx += sizeof(struct fpsimd_context);

	if (user->fault_code) {
		struct esr_context esr = {
			.head.magic = ESR_MAGIC,
			.head.size = sizeof(esr),
			.esr = user->fault_code,
		};

		err |= __copy_to_user(ctx, &esr, sizeof(esr));
		ctx += sizeof(esr);
	}

	err |= __copy_to_user(ctx, &terminator, sizeof(terminator));
	return err;
}

static int setup_rt_frame(int usig, struct ksignal *ksig, sigset_t *set,
			  struct pt_regs *regs)
{
	struct frame_record __user *next_frame;
	struct rt_sigframe __user *frame;
	unsigned long sp, sp_top;
	int err = 0;

	el0_save_current();

	sp = sp_top = sigsp(regs->sp, ksig);
	sp = round_down(sp - sizeof(struct frame_record), 16);
	next_frame = (struct frame_record __user *)sp;
	sp -= round_up(sizeof(struct rt_sigframe), 16);
	frame = (struct rt_sigframe __user *)sp;

	if (!access_ok(frame, sp_top - sp))
		return 1;

	err |= __put_user(0, &frame->uc.uc_flags);
	err |= __put_user(NULL, &frame->uc.uc_link);
	err |= __save_altstack(&frame->uc.uc_stack, regs->sp);
	err |= setup_sigframe(frame, next_frame, regs, set);
	if (err)
		return err;

	regs->regs[0] = usig;
	regs->sp = (unsigned long)frame;
	regs->regs[29] = (unsigned long)&next_frame->fp;
	regs->pc = (unsigned long)ksig->ka.sa.sa_handler;
	regs->pstate &= ~PSR_TCO_BIT;

	if (ksig->ka.sa.sa_flags & SA_RESTORER)
		regs->regs[30] = (unsigned long)ksig->ka.sa.sa_restorer;
	else
		regs->regs[30] = (unsigned long)VDSO_SYMBOL(current->mm->context.vdso,
							    sigtramp);

	if (ksig->ka.sa.sa_flags & SA_SIGINFO) {
		err |= copy_siginfo_to_user(&frame->info, &ksig->info);
		regs->regs[1] = (unsigned long)&frame->info;
		regs->regs[2] = (unsigned long)&frame->uc;
	}

	return err;
}

static void handle_signal(struct ksignal *ksig, struct pt_regs *regs)
{
	int ret;

	rseq_signal_deliver(ksig, regs);

	ret = setup_rt_frame(ksig->sig, ksig, sigmask_to_save(), regs);
	ret |= !valid_user_regs(&regs->user_regs, current);

	signal_setup_done(ret, ksig, test_thread_flag(TIF_SINGLESTEP));
}

void do_signal(struct pt_regs *regs)
{
	unsigned long continue_addr = 0, restart_addr = 0;
	bool syscall = in_syscall(regs);
	struct ksignal ksig;
	int retval = 0;

	if (syscall) {
		continue_addr = regs->pc;
		restart_addr = continue_addr - 4;
		retval = regs->regs[0];

		forget_syscall(regs);

		switch (retval) {
		case -ERESTARTNOHAND:
		case -ERESTARTSYS:
		case -ERESTARTNOINTR:
		case -ERESTART_RESTARTBLOCK:
			regs->regs[0] = regs->orig_x0;
			regs->pc = restart_addr;
			break;
		}
	}

	if (get_signal(&ksig)) {
		if (regs->pc == restart_addr &&
		    (retval == -ERESTARTNOHAND ||
		     retval == -ERESTART_RESTARTBLOCK ||
		     (retval == -ERESTARTSYS &&
		      !(ksig.ka.sa.sa_flags & SA_RESTART)))) {
			syscall_set_return_value(current, regs, -EINTR, 0);
			regs->pc = continue_addr;
		}

		handle_signal(&ksig, regs);
		return;
	}

	if (syscall && regs->pc == restart_addr) {
		if (retval == -ERESTART_RESTARTBLOCK)
			regs->regs[8] = __NR_restart_syscall;
		user_rewind_single_step(current);
	}

	restore_saved_sigmask();
}

const unsigned long signal_minsigstksz =
	round_up(sizeof(struct rt_sigframe), 16) +
	round_up(sizeof(struct frame_record), 16) + 16;
