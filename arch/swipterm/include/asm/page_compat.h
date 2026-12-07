/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PAGE_COMPAT_H
#define __ASM_PAGE_COMPAT_H

#include <linux/mutex.h>
#include <linux/xarray.h>

struct mm_struct;
struct task_struct;

#define PR_SWIPTERM_FORCE_PAGE_COMPAT	0x53575043

/* Set by execve and inherited by fork, so it always agrees with the AT_PAGESZ of the program. */
struct swipterm_page_compat {
	struct mutex lock;
	struct task_struct *owner;
	struct xarray pages;
};

long swipterm_page_compat_mmap(struct swipterm_page_compat *pc,
			       unsigned long addr, unsigned long len,
			       unsigned long prot, unsigned long flags,
			       unsigned long fd, unsigned long off);

struct pt_regs;
asmlinkage long __arm64_sys_swipterm_brk(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_munmap(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_mprotect(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_madvise(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_mremap(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_mincore(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_msync(const struct pt_regs *regs);
asmlinkage long __arm64_sys_swipterm_prctl(const struct pt_regs *regs);

int swipterm_page_compat_dup(struct mm_struct *oldmm, struct mm_struct *mm);
void swipterm_page_compat_free(struct mm_struct *mm);

#endif
