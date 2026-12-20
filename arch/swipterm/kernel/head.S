/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/linkage.h>
#include <linux/init.h>
#include <generated/asm-offsets.h>
#include <asm/ptrace.h>
#include <asm/thread_info.h>

	.arch_extension simd

#ifdef __MACH__
#define C_SYM(name) _##name
	.globl	_init_thread_union, _init_stack
	.zerofill __DATA,__bss,_init_thread_union,THREAD_SIZE,THREAD_SHIFT
	.set	_init_stack, _init_thread_union
#else
#define C_SYM(name) name
#endif

	__INIT

SYM_FUNC_START(swipterm_kernel_start)
#ifdef __MACH__
	adrp	x1, _init_task@PAGE
	add	x28, x1, _init_task@PAGEOFF
	adrp	x1, _init_thread_union@PAGE
	add	x1, x1, _init_thread_union@PAGEOFF
#else
	adrp	x1, init_task
	add	x28, x1, :lo12:init_task
	adrp	x1, init_thread_union
	add	x1, x1, :lo12:init_thread_union
#endif
	add	x1, x1, #THREAD_SIZE
	sub	sp, x1, #PT_REGS_SIZE
	mov	x29, xzr
	mov	x30, xzr
	bl	C_SYM(swipterm_setup)
	b	C_SYM(start_kernel)
SYM_FUNC_END(swipterm_kernel_start)

	.text

/* x0: idle task; sp: top of its stack, set by the host. */
SYM_FUNC_START(swipterm_secondary_entry)
	mov	x28, x0
	mov	x29, xzr
	mov	x30, xzr
	b	C_SYM(swipterm_secondary_start)
SYM_FUNC_END(swipterm_secondary_entry)

/*
 * x18 is neither saved nor restored: it belongs to the host thread.
 * x0: prev, x1: next; returns prev.
 */
SYM_FUNC_START(__swipterm_switch)
	add	x8, x0, #TSK_CTX
	mov	x9, sp
	stp	x19, x20, [x8], #16
	stp	x21, x22, [x8], #16
	stp	x23, x24, [x8], #16
	stp	x25, x26, [x8], #16
	stp	x27, x29, [x8], #16
	stp	x9, x30, [x8], #16
	stp	d8, d9, [x8], #16
	stp	d10, d11, [x8], #16
	stp	d12, d13, [x8], #16
	stp	d14, d15, [x8]

	add	x8, x1, #TSK_CTX
	ldp	x19, x20, [x8], #16
	ldp	x21, x22, [x8], #16
	ldp	x23, x24, [x8], #16
	ldp	x25, x26, [x8], #16
	ldp	x27, x29, [x8], #16
	ldp	x9, x30, [x8], #16
	ldp	d8, d9, [x8], #16
	ldp	d10, d11, [x8], #16
	ldp	d12, d13, [x8], #16
	ldp	d14, d15, [x8]
	mov	sp, x9
	mov	x28, x1
	ret
SYM_FUNC_END(__swipterm_switch)

/* x19: kthread function or 0, x20: its argument. */
SYM_CODE_START(ret_from_fork)
	bl	C_SYM(schedule_tail)
	cbz	x19, 1f
	mov	x0, x20
	blr	x19
1:	mov	x29, xzr
	b	C_SYM(el0_loop)
SYM_CODE_END(ret_from_fork)

/* call_on_stack(arg, func, stack_top) */
SYM_FUNC_START(call_on_stack)
	stp	x29, x30, [sp, #-16]!
	mov	x29, sp
	mov	sp, x2
	blr	x1
	mov	sp, x29
	ldp	x29, x30, [sp], #16
	ret
SYM_FUNC_END(call_on_stack)

SYM_FUNC_START(swipterm_kernel_async_irq)
	stp	x27, xzr, [sp, #-16]!
	sub	sp, sp, #0x340
	stp	x0, x1, [sp, #0x000]
	stp	x2, x3, [sp, #0x010]
	stp	x4, x5, [sp, #0x020]
	stp	x6, x7, [sp, #0x030]
	stp	x8, x9, [sp, #0x040]
	stp	x10, x11, [sp, #0x050]
	stp	x12, x13, [sp, #0x060]
	stp	x14, x15, [sp, #0x070]
	stp	x16, x17, [sp, #0x080]
	stp	xzr, x19, [sp, #0x090]
	stp	x20, x21, [sp, #0x0a0]
	stp	x22, x23, [sp, #0x0b0]
	stp	x24, x25, [sp, #0x0c0]
	stp	x26, xzr, [sp, #0x0d0]
	stp	x28, x29, [sp, #0x0e0]
	add	x9, sp, #0x350
	stp	x30, x9, [sp, #0x0f0]
	mrs	x9, nzcv
	mov	x10, #PSR_MODE_EL1h
	orr	x9, x9, x10
	stp	x27, x9, [sp, #0x100]
	mov	w9, #-1
	stp	xzr, x9, [sp, #0x110]
	mrs	x9, fpsr
	mrs	x10, fpcr
	stp	x9, x10, [sp, #0x120]
	stp	x29, x27, [sp, #0x130]
	stp	q0, q1, [sp, #0x140]
	stp	q2, q3, [sp, #0x160]
	stp	q4, q5, [sp, #0x180]
	stp	q6, q7, [sp, #0x1a0]
	stp	q8, q9, [sp, #0x1c0]
	stp	q10, q11, [sp, #0x1e0]
	stp	q12, q13, [sp, #0x200]
	stp	q14, q15, [sp, #0x220]
	stp	q16, q17, [sp, #0x240]
	stp	q18, q19, [sp, #0x260]
	stp	q20, q21, [sp, #0x280]
	stp	q22, q23, [sp, #0x2a0]
	stp	q24, q25, [sp, #0x2c0]
	stp	q26, q27, [sp, #0x2e0]
	stp	q28, q29, [sp, #0x300]
	stp	q30, q31, [sp, #0x320]
	add	x29, sp, #0x130
	mov	x0, sp
	bl	C_SYM(swipterm_deliver_irq)
	ldp	x9, x10, [sp, #0x120]
	msr	fpsr, x9
	msr	fpcr, x10
	ldp	q0, q1, [sp, #0x140]
	ldp	q2, q3, [sp, #0x160]
	ldp	q4, q5, [sp, #0x180]
	ldp	q6, q7, [sp, #0x1a0]
	ldp	q8, q9, [sp, #0x1c0]
	ldp	q10, q11, [sp, #0x1e0]
	ldp	q12, q13, [sp, #0x200]
	ldp	q14, q15, [sp, #0x220]
	ldp	q16, q17, [sp, #0x240]
	ldp	q18, q19, [sp, #0x260]
	ldp	q20, q21, [sp, #0x280]
	ldp	q22, q23, [sp, #0x2a0]
	ldp	q24, q25, [sp, #0x2c0]
	ldp	q26, q27, [sp, #0x2e0]
	ldp	q28, q29, [sp, #0x300]
	ldp	q30, q31, [sp, #0x320]
	ldr	x9, [sp, #0x108]
	msr	nzcv, x9
	ldp	x0, x1, [sp, #0x000]
	ldp	x2, x3, [sp, #0x010]
	ldp	x4, x5, [sp, #0x020]
	ldp	x6, x7, [sp, #0x030]
	ldp	x8, x9, [sp, #0x040]
	ldp	x10, x11, [sp, #0x050]
	ldp	x12, x13, [sp, #0x060]
	ldp	x14, x15, [sp, #0x070]
	ldp	x16, x17, [sp, #0x080]
	ldr	x29, [sp, #0x0e8]
	ldr	x30, [sp, #0x0f0]
	add	sp, sp, #0x340
	ldr	x27, [sp], #16
SYM_INNER_LABEL(swipterm_kernel_async_irq_ret, SYM_L_GLOBAL)
	br	x27
SYM_FUNC_END(swipterm_kernel_async_irq)
