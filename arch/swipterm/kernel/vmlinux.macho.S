/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/cache.h>
#include <asm/page.h>

/*
 * The linker lays out sections in the order they first appear, and a literal section only appears with a literal in
 * it. Linked first, this object orders and aligns the sections of the kernel; sections.S names their bounds.
 */

	.macro	text name, align=0
	.section __TEXT,\name,regular,pure_instructions
	.p2align \align
	.endm

	.macro	data name, align=0
	.section __KERNEL,\name
	.p2align \align
	.endm

	text	__kernel_text, PAGE_SHIFT
	text	__noinstr_text
	text	__cpuidle_text
	text	__sched_text
	text	__lock_text
	text	__irqentry_text
	text	__softirq_text
	text	__ref_text
	text	__init_text
	text	__exit_text

	data	__kernel_rodata
	.section __KERNEL,__kernel_cstring,cstring_literals
	.asciz	""
	.section __KERNEL,__kernel_lit4,4byte_literals
	.long	0
	.section __KERNEL,__kernel_lit8,8byte_literals
	.quad	0
	.section __KERNEL,__kernel_lit16,16byte_literals
	.quad	0, 0
	data	__ref_rodata
	data	__sched_stop
	data	__sched_dl
	data	__sched_rt
	data	__sched_fair
	data	__sched_ext
	data	__sched_idle
	data	__ro_after_init
	data	__builtin_fw
	data	__param
	data	__modver
	data	__ex_table
	data	__notes
	data	__modinfo

	data	__init_data
	data	__init_rodata
	data	__init_setup
	data	__initcallearly
	data	__initcall0
	data	__initcall0s
	data	__initcall1
	data	__initcall1s
	data	__initcall2
	data	__initcall2s
	data	__initcall3
	data	__initcall3s
	data	__initcall4
	data	__initcall4s
	data	__initcall5
	data	__initcall5s
	data	__initcallrootfs
	data	__initcall6
	data	__initcall6s
	data	__initcall7
	data	__initcall7s
	data	__con_initcall
	data	__early_lsm_info
	data	__lsm_info
	data	__earlycon
	data	__reservedmem_of
	data	__reservedmem_oe
	data	__irqchip_of
	data	__irqchip_oe
	data	__clk_of
	data	__clk_oe
	data	__timer_of
	data	__timer_oe
	data	__exit_data
	data	__exitcall
	data	__percpu_first, PAGE_SHIFT
	data	__percpu_page, PAGE_SHIFT
	data	__percpu_rdmost, L1_CACHE_SHIFT
	data	__percpu, L1_CACHE_SHIFT
	data	__percpu_shared

	data	__kernel_data
	data	__once
	data	__ref_data
	data	__bug_table
	data	__addressable
