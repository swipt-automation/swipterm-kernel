/* SPDX-License-Identifier: GPL-2.0-only */

/* The symbols of a linker script, as aliases to the bounds of the sections laid out by vmlinux.macho.S. */

	.macro	alias sym, target
	.globl	_\sym
	.set	_\sym, \target
	.endm

	.macro	start sym, segment, section
	alias	\sym, section$start$\segment\()$\section
	.endm

	.macro	end sym, segment, section
	alias	\sym, section$end$\segment\()$\section
	.endm

	.macro	bounds start_sym, end_sym, segment, section
	start	\start_sym, \segment, \section
	end	\end_sym, \segment, \section
	.endm

	start	_text, __TEXT, __kernel_text
	start	_stext, __TEXT, __kernel_text
	start	swipterm_kernel_text_start, __TEXT, __kernel_text
	end	_etext, __TEXT, __exit_text
	end	swipterm_kernel_text_end, __TEXT, __exit_text
	bounds	__noinstr_text_start, __noinstr_text_end, __TEXT, __noinstr_text
	bounds	__cpuidle_text_start, __cpuidle_text_end, __TEXT, __cpuidle_text
	bounds	__sched_text_start, __sched_text_end, __TEXT, __sched_text
	bounds	__lock_text_start, __lock_text_end, __TEXT, __lock_text
	bounds	__irqentry_text_start, __irqentry_text_end, __TEXT, __irqentry_text
	bounds	__softirqentry_text_start, __softirqentry_text_end, __TEXT, __softirq_text
	bounds	_sinittext, _einittext, __TEXT, __init_text

	start	__start_rodata, __KERNEL, __kernel_rodata
	end	__end_rodata, __KERNEL, __modinfo
	start	__sched_class_highest, __KERNEL, __sched_stop
	end	__sched_class_lowest, __KERNEL, __sched_idle
	bounds	__start_ro_after_init, __end_ro_after_init, __KERNEL, __ro_after_init
	bounds	__start_builtin_fw, __end_builtin_fw, __KERNEL, __builtin_fw
	bounds	__start___param, __stop___param, __KERNEL, __param
	bounds	__start___modver, __stop___modver, __KERNEL, __modver
	bounds	__start___ex_table, __stop___ex_table, __KERNEL, __ex_table
	bounds	__start_notes, __stop_notes, __KERNEL, __notes

	start	__init_begin, __KERNEL, __init_data
	bounds	__setup_start, __setup_end, __KERNEL, __init_setup
	start	__initcall_start, __KERNEL, __initcallearly
	start	__initcall0_start, __KERNEL, __initcall0
	start	__initcall1_start, __KERNEL, __initcall1
	start	__initcall2_start, __KERNEL, __initcall2
	start	__initcall3_start, __KERNEL, __initcall3
	start	__initcall4_start, __KERNEL, __initcall4
	start	__initcall5_start, __KERNEL, __initcall5
	start	__initcallrootfs_start, __KERNEL, __initcallrootfs
	start	__initcall6_start, __KERNEL, __initcall6
	start	__initcall7_start, __KERNEL, __initcall7
	end	__initcall_end, __KERNEL, __initcall7s
	bounds	__con_initcall_start, __con_initcall_end, __KERNEL, __con_initcall
	bounds	__start_early_lsm_info, __end_early_lsm_info, __KERNEL, __early_lsm_info
	bounds	__start_lsm_info, __end_lsm_info, __KERNEL, __lsm_info
	bounds	__earlycon_table, __earlycon_table_end, __KERNEL, __earlycon
	start	__reservedmem_of_table, __KERNEL, __reservedmem_of
	start	__irqchip_of_table, __KERNEL, __irqchip_of
	start	__clk_of_table, __KERNEL, __clk_of
	start	__timer_of_table, __KERNEL, __timer_of
	start	__per_cpu_load, __KERNEL, __percpu_first
	start	__per_cpu_start, __KERNEL, __percpu_first
	end	__per_cpu_end, __KERNEL, __percpu_shared
	end	__init_end, __KERNEL, __percpu_shared

	start	_sdata, __KERNEL, __kernel_data
	bounds	__start_once, __end_once, __KERNEL, __once
	bounds	__start___bug_table, __stop___bug_table, __KERNEL, __bug_table
	end	_edata, __KERNEL, __addressable
	bounds	__bss_start, __bss_stop, __KERNEL, __kernel_bss
	end	_end, __KERNEL, __kernel_bss
