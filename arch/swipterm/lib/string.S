/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/export.h>
#include <linux/linkage.h>

	.arch_extension simd
	.text

/* Every source byte of a short copy is loaded before the first store. */
SYM_FUNC_START(memmove)
	add	x4, x1, x2
	add	x5, x0, x2
	cmp	x2, #128
	b.hi	.Lmove_large
	cmp	x2, #64
	b.hi	.Lmove_128
	cmp	x2, #32
	b.hi	.Lmove_64
	cmp	x2, #16
	b.hs	.Lmove_32
	tbnz	x2, #3, .Lmove_15
	tbnz	x2, #2, .Lmove_7
	cbz	x2, 1f
	lsr	x3, x2, #1
	ldrb	w6, [x1]
	ldrb	w7, [x1, x3]
	ldrb	w8, [x4, #-1]
	strb	w6, [x0]
	strb	w7, [x0, x3]
	strb	w8, [x5, #-1]
1:	ret

.Lmove_7:
	ldr	w6, [x1]
	ldr	w7, [x4, #-4]
	str	w6, [x0]
	str	w7, [x5, #-4]
	ret

.Lmove_15:
	ldr	x6, [x1]
	ldr	x7, [x4, #-8]
	str	x6, [x0]
	str	x7, [x5, #-8]
	ret

.Lmove_32:
	ldr	q0, [x1]
	ldr	q1, [x4, #-16]
	str	q0, [x0]
	str	q1, [x5, #-16]
	ret

.Lmove_64:
	ldp	q0, q1, [x1]
	ldp	q2, q3, [x4, #-32]
	stp	q0, q1, [x0]
	stp	q2, q3, [x5, #-32]
	ret

.Lmove_128:
	ldp	q0, q1, [x1]
	ldp	q2, q3, [x1, #32]
	ldp	q4, q5, [x4, #-64]
	ldp	q6, q7, [x4, #-32]
	stp	q0, q1, [x0]
	stp	q2, q3, [x0, #32]
	stp	q4, q5, [x5, #-64]
	stp	q6, q7, [x5, #-32]
	ret

.Lmove_large:
	sub	x3, x0, x1
	cmp	x3, x2
	b.lo	.Lmove_backward

	ldp	q16, q17, [x4, #-64]
	ldp	q18, q19, [x4, #-32]
	mov	x6, x0
2:	ldp	q0, q1, [x1]
	ldp	q2, q3, [x1, #32]
	add	x1, x1, #64
	stp	q0, q1, [x6]
	stp	q2, q3, [x6, #32]
	add	x6, x6, #64
	sub	x2, x2, #64
	cmp	x2, #64
	b.hi	2b
	stp	q16, q17, [x5, #-64]
	stp	q18, q19, [x5, #-32]
	ret

.Lmove_backward:
	ldp	q16, q17, [x1]
	ldp	q18, q19, [x1, #32]
3:	ldp	q0, q1, [x4, #-32]
	ldp	q2, q3, [x4, #-64]!
	stp	q0, q1, [x5, #-32]
	stp	q2, q3, [x5, #-64]!
	sub	x2, x2, #64
	cmp	x2, #64
	b.hi	3b
	stp	q16, q17, [x0]
	stp	q18, q19, [x0, #32]
	ret
SYM_FUNC_END(memmove)
SYM_FUNC_ALIAS(memcpy, memmove)
EXPORT_SYMBOL(memmove)
EXPORT_SYMBOL(memcpy)

SYM_FUNC_START(memset)
	dup	v0.16b, w1
	add	x5, x0, x2
	cmp	x2, #64
	b.hi	.Lset_large
	cmp	x2, #32
	b.hi	.Lset_64
	cmp	x2, #16
	b.hs	.Lset_32
	tbnz	x2, #3, .Lset_15
	tbnz	x2, #2, .Lset_7
	cbz	x2, 1f
	lsr	x3, x2, #1
	strb	w1, [x0]
	strb	w1, [x0, x3]
	strb	w1, [x5, #-1]
1:	ret

.Lset_7:
	str	s0, [x0]
	str	s0, [x5, #-4]
	ret

.Lset_15:
	str	d0, [x0]
	str	d0, [x5, #-8]
	ret

.Lset_32:
	str	q0, [x0]
	str	q0, [x5, #-16]
	ret

.Lset_64:
	stp	q0, q0, [x0]
	stp	q0, q0, [x5, #-32]
	ret

.Lset_large:
	mov	x6, x0
2:	stp	q0, q0, [x6]
	stp	q0, q0, [x6, #32]
	add	x6, x6, #64
	sub	x2, x2, #64
	cmp	x2, #64
	b.hi	2b
	stp	q0, q0, [x5, #-64]
	stp	q0, q0, [x5, #-32]
	ret
SYM_FUNC_END(memset)
EXPORT_SYMBOL(memset)

#ifdef __MACH__
/* The compiler calls these Darwin libc functions on its own. */
SYM_FUNC_START(bzero)
	mov	x2, x1
	mov	w1, wzr
	b	_memset
SYM_FUNC_END(bzero)

SYM_FUNC_START(memset_pattern16)
	ldr	q0, [x1]
	b	2f
1:	str	q0, [x0], #16
	sub	x2, x2, #16
2:	cmp	x2, #16
	b.hs	1b
	mov	x3, xzr
	b	4f
3:	ldrb	w4, [x1, x3]
	strb	w4, [x0, x3]
	add	x3, x3, #1
4:	cmp	x3, x2
	b.lo	3b
	ret
SYM_FUNC_END(memset_pattern16)
#endif
