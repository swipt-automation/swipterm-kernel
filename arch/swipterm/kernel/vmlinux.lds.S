/* SPDX-License-Identifier: GPL-2.0-only */
#include <asm/cache.h>
#include <asm/host.h>
#include <asm/page.h>
#include <asm/thread_info.h>

#define RUNTIME_DISCARD_EXIT
#include <asm-generic/vmlinux.lds.h>

OUTPUT_ARCH(aarch64)
ENTRY(swipterm_kernel_start)

jiffies = jiffies_64;

/* Layout required by asm/host.h: executable | initialized data | NOBITS. */
SECTIONS
{
	. = SWIPTERM_IMAGE_ALIGN;
	_text = .;
	_stext = .;
	.text : {
		TEXT_TEXT
		IRQENTRY_TEXT
		SOFTIRQENTRY_TEXT
		ENTRY_TEXT
		SCHED_TEXT
		LOCK_TEXT
		KPROBES_TEXT
	}
	.init.text : {
		_sinittext = .;
		INIT_TEXT
		_einittext = .;
	}
	.exit.text : { EXIT_TEXT }
	_etext = .;

	. = ALIGN(SWIPTERM_IMAGE_ALIGN);
	RO_DATA(PAGE_SIZE)
	EXCEPTION_TABLE(8)
	.got : { *(.got) *(.got.*) }

	. = ALIGN(PAGE_SIZE);
	__init_begin = .;
	INIT_DATA_SECTION(16)
	.exit.data : { EXIT_DATA }
	PERCPU_SECTION(L1_CACHE_BYTES)
	. = ALIGN(PAGE_SIZE);
	__init_end = .;

	_sdata = .;
	RW_DATA(L1_CACHE_BYTES, PAGE_SIZE, THREAD_SIZE)
	_edata = .;

	. = ALIGN(SWIPTERM_IMAGE_ALIGN);
	BSS_SECTION(0, PAGE_SIZE, PAGE_SIZE)
	_end = .;

	STABS_DEBUG
	DWARF_DEBUG
	ELF_DETAILS

	DISCARDS
}
