/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_STRING_H
#define __ASM_STRING_H

#define __HAVE_ARCH_MEMCPY
void *memcpy(void *dst, const void *src, __kernel_size_t n);

#define __HAVE_ARCH_MEMMOVE
void *memmove(void *dst, const void *src, __kernel_size_t n);

#define __HAVE_ARCH_MEMSET
void *memset(void *dst, int c, __kernel_size_t n);

#endif
