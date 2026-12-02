/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_CMPXCHG_H
#define __ASM_CMPXCHG_H

#include <linux/build_bug.h>
#include <linux/compiler.h>

#include <asm/barrier.h>
#include <arm64/include/asm/atomic_ll_sc.h>

#define __XCHG_CASE(w, sfx, name, sz, mb, acq, rel, cl)			\
static inline u##sz __xchg_case_##name##sz(u##sz x, volatile void *ptr)	\
{									\
	u##sz ret;							\
	unsigned long tmp;						\
									\
	asm volatile(							\
	"	prfm	pstl1strm, %2\n"				\
	"1:	ld" #acq "xr" #sfx "\t%" #w "0, %2\n"			\
	"	st" #rel "xr" #sfx "\t%w1, %" #w "3, %2\n"		\
	"	cbnz	%w1, 1b\n"					\
	"	" #mb							\
	: "=&r" (ret), "=&r" (tmp), "+Q" (*(u##sz *)ptr)		\
	: "r" (x)							\
	: cl);								\
									\
	return ret;							\
}

#define __XCHG_CASES(name, mb, acq, rel, cl)				\
	__XCHG_CASE(w, b, name,  8, mb, acq, rel, cl)			\
	__XCHG_CASE(w, h, name, 16, mb, acq, rel, cl)			\
	__XCHG_CASE(w,  , name, 32, mb, acq, rel, cl)			\
	__XCHG_CASE( ,  , name, 64, mb, acq, rel, cl)

__XCHG_CASES(, , , , "cc")
__XCHG_CASES(acq_, , a, , "memory")
__XCHG_CASES(rel_, , , l, "memory")
__XCHG_CASES(mb_, dmb ish, , l, "memory")

#undef __XCHG_CASES
#undef __XCHG_CASE

#define __SIZED_GEN(fn, case_fn, sfx, proto, args)			\
static __always_inline unsigned long fn##sfx proto			\
{									\
	switch (size) {							\
	case 1:								\
		return case_fn##sfx##_8 args;				\
	case 2:								\
		return case_fn##sfx##_16 args;				\
	case 4:								\
		return case_fn##sfx##_32 args;				\
	case 8:								\
		return case_fn##sfx##_64 args;				\
	default:							\
		BUILD_BUG();						\
	}								\
	unreachable();							\
}

#define __XCHG_GEN(sfx)							\
	__SIZED_GEN(__arch_xchg, __xchg_case, sfx,			\
		    (unsigned long x, volatile void *ptr, int size), (x, ptr))
#define __CMPXCHG_GEN(sfx)						\
	__SIZED_GEN(__cmpxchg, __ll_sc__cmpxchg_case, sfx,		\
		    (volatile void *ptr, unsigned long old,		\
		     unsigned long new, int size), (ptr, old, new))

__XCHG_GEN()
__XCHG_GEN(_acq)
__XCHG_GEN(_rel)
__XCHG_GEN(_mb)
__CMPXCHG_GEN()
__CMPXCHG_GEN(_acq)
__CMPXCHG_GEN(_rel)
__CMPXCHG_GEN(_mb)

#undef __XCHG_GEN
#undef __CMPXCHG_GEN
#undef __SIZED_GEN

#define __xchg_wrapper(sfx, ptr, x)					\
	((__typeof__(*(ptr)))__arch_xchg##sfx((unsigned long)(x), (ptr),	\
					      sizeof(*(ptr))))

#define arch_xchg_relaxed(...)	__xchg_wrapper(, __VA_ARGS__)
#define arch_xchg_acquire(...)	__xchg_wrapper(_acq, __VA_ARGS__)
#define arch_xchg_release(...)	__xchg_wrapper(_rel, __VA_ARGS__)
#define arch_xchg(...)		__xchg_wrapper(_mb, __VA_ARGS__)

#define __cmpxchg_wrapper(sfx, ptr, o, n)				\
	((__typeof__(*(ptr)))__cmpxchg##sfx((ptr), (unsigned long)(o),	\
					    (unsigned long)(n), sizeof(*(ptr))))

#define arch_cmpxchg_relaxed(...)	__cmpxchg_wrapper(, __VA_ARGS__)
#define arch_cmpxchg_acquire(...)	__cmpxchg_wrapper(_acq, __VA_ARGS__)
#define arch_cmpxchg_release(...)	__cmpxchg_wrapper(_rel, __VA_ARGS__)
#define arch_cmpxchg(...)		__cmpxchg_wrapper(_mb, __VA_ARGS__)
#define arch_cmpxchg_local		arch_cmpxchg_relaxed

#define arch_cmpxchg64_relaxed		arch_cmpxchg_relaxed
#define arch_cmpxchg64_acquire		arch_cmpxchg_acquire
#define arch_cmpxchg64_release		arch_cmpxchg_release
#define arch_cmpxchg64			arch_cmpxchg
#define arch_cmpxchg64_local		arch_cmpxchg_local

#endif
