/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/linkage.h>
#include <asm/page.h>

	.globl _vdso_start, _vdso_end
	.section __DATA,__const
	.balign PAGE_SIZE
_vdso_start:
	.incbin "arch/ish/kernel/vdso/vdso.so"
	.balign PAGE_SIZE
_vdso_end:
