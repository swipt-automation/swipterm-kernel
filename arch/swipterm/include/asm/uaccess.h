/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_UACCESS_H
#define __ASM_UACCESS_H

#include <linux/bitops.h>
#include <linux/compiler.h>
#include <linux/sched.h>
#include <linux/thread_info.h>
#include <asm/processor.h>

#define untagged_addr(addr) ({						\
	u64 __addr = (__force u64)(addr);				\
	__addr &= sign_extend64(__addr, 55);				\
	(__force __typeof__(addr))__addr;				\
})

static inline int __access_ok(const void __user *ptr, unsigned long size)
{
	unsigned long addr = (unsigned long)ptr;

	if ((current->flags & PF_KTHREAD) || test_thread_flag(TIF_TAGGED_ADDR))
		addr = untagged_addr(addr);

	return size <= TASK_SIZE_MAX && addr <= TASK_SIZE_MAX - size;
}
#define __access_ok __access_ok

unsigned long __must_check raw_copy_from_user(void *to, const void __user *from,
					      unsigned long n);
unsigned long __must_check raw_copy_to_user(void __user *to, const void *from,
					    unsigned long n);
unsigned long __must_check __clear_user(void __user *to, unsigned long n);
#define __clear_user __clear_user

int __get_user_fn(size_t size, const void __user *from, void *to);
#define __get_user_fn __get_user_fn
int __put_user_fn(size_t size, void __user *to, void *from);
#define __put_user_fn __put_user_fn

bool swipterm_kernel_write_allowed(const void *unsafe_dst, size_t size);

#define __get_kernel_nofault(dst, src, type, err_label)			\
do {									\
	*(type *)(dst) = READ_ONCE(*(type *)(src));			\
	if (0)								\
		goto err_label;						\
} while (0)

#define __put_kernel_nofault(dst, src, type, err_label)			\
do {									\
	if (unlikely(!swipterm_kernel_write_allowed((dst), sizeof(type)))) \
		goto err_label;						\
	WRITE_ONCE(*(type *)(dst), *(type *)(src));			\
} while (0)

int uaccess_fault(unsigned long addr, bool write);

#include <asm-generic/uaccess.h>

#endif
