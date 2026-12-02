/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_VDSO_PROCESSOR_H
#define __ASM_VDSO_PROCESSOR_H

#ifndef __ASSEMBLY__

#ifdef BUILD_VDSO
static inline void cpu_relax(void)
{
	asm volatile("yield" ::: "memory");
}
#else
#include <asm/processor.h>
#endif

#endif

#endif
