/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_ELF_H
#define __ASM_ELF_H

#include <asm/hwcap.h>
#include <asm/ptrace.h>

#define R_AARCH64_NONE		256
#define R_AARCH64_ABS64		257
#define R_AARCH64_RELATIVE	1027

#define ELF_CLASS		ELFCLASS64
#define ELF_DATA		ELFDATA2LSB
#define ELF_ARCH		EM_AARCH64
#define ELF_PLATFORM		("aarch64")

#define elf_check_arch(x)	((x)->e_machine == EM_AARCH64)

#define elf_read_implies_exec(ex, stk)	((stk) == EXSTACK_ENABLE_X)

#define CORE_DUMP_USE_REGSET
#define ELF_EXEC_PAGESIZE	PAGE_SIZE
#define ELF_ET_DYN_BASE		(2 * (TASK_SIZE / 3))

#ifndef __ASSEMBLY__

#include <uapi/linux/elf.h>
#include <linux/sched.h>
#include <linux/types.h>
#include <asm/processor.h>

typedef unsigned long elf_greg_t;

#define ELF_NGREG (sizeof(struct user_pt_regs) / sizeof(elf_greg_t))
#define ELF_CORE_COPY_REGS(dest, regs)	\
	*(struct user_pt_regs *)&(dest) = (regs)->user_regs;

typedef elf_greg_t elf_gregset_t[ELF_NGREG];
typedef struct user_fpsimd_state elf_fpregset_t;

#define ELF_PLAT_INIT(_r, load_addr)	(_r)->regs[0] = 0

#define SET_PERSONALITY(ex)	(current->personality &= ~READ_IMPLIES_EXEC)

extern const unsigned long signal_minsigstksz;

#define ARCH_DLINFO							\
do {									\
	NEW_AUX_ENT(AT_SYSINFO_EHDR,					\
		    (elf_addr_t)current->mm->context.vdso);		\
	NEW_AUX_ENT(AT_MINSIGSTKSZ, signal_minsigstksz);		\
} while (0)

/* A page_compat mm loads segments and reports AT_PAGESZ at 4K granularity. */
struct file;
unsigned long swipterm_elf_min_align(void);
unsigned long swipterm_elf_vm_mmap(struct file *file, unsigned long addr,
				   unsigned long len, unsigned long prot,
				   unsigned long flags, unsigned long off);
int swipterm_elf_vm_munmap(unsigned long addr, size_t len);
int __must_check swipterm_elf_vm_brk_flags(unsigned long addr,
					   unsigned long len,
					   unsigned long flags);
int swipterm_elf_setup_page_compat(struct elf64_hdr *ex,
				   struct elf64_phdr *phdr,
				   struct elf64_hdr *interp_ex,
				   struct elf64_phdr *interp_phdr);

#define ELF_MIN_ALIGN			swipterm_elf_min_align()
#define ELF_AT_PAGESZ			ELF_MIN_ALIGN
#define elf_vm_mmap			swipterm_elf_vm_mmap
#define elf_vm_munmap			swipterm_elf_vm_munmap
#define elf_vm_brk_flags		swipterm_elf_vm_brk_flags
#define arch_elf_setup_page_compat	swipterm_elf_setup_page_compat

#define ARCH_HAS_SETUP_ADDITIONAL_PAGES
struct linux_binprm;
int arch_setup_additional_pages(struct linux_binprm *bprm, int uses_interp);

#define STACK_RND_MASK	(0x3ffff >> (PAGE_SHIFT - 12))

#endif
#endif
