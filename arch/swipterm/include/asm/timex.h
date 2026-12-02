/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_TIMEX_H
#define __ASM_TIMEX_H

#include <asm/host.h>

typedef unsigned long cycles_t;
#define cycles_t cycles_t

static inline cycles_t get_cycles(void)
{
	return swipterm_host_counter();
}
#define get_cycles get_cycles

#include <asm-generic/timex.h>

#endif
