/* SPDX-License-Identifier: GPL-2.0-only */
#include <linux/linkage.h>
#include <asm/page.h>

#ifdef __MACH__
	.section __DATA,__const
#else
	.section .rodata, "a"
#endif
	.balign PAGE_SIZE
SYM_DATA_START(vdso_start)
	.incbin "arch/swipterm/kernel/vdso/vdso.so"
	.balign PAGE_SIZE
SYM_DATA_END_LABEL(vdso_start, SYM_L_GLOBAL, vdso_end)
