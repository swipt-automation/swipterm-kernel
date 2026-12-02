/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/linkage.h>
#include <asm/page.h>

	.globl vdso_start, vdso_end
	.section .rodata, "a"
	.balign PAGE_SIZE
vdso_start:
	.incbin "arch/swipterm/kernel/vdso/vdso.so"
	.balign PAGE_SIZE
vdso_end:

	.previous
