/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_DELAY_H
#define __ASM_DELAY_H

void __delay(unsigned long cycles);
void __udelay(unsigned long usecs);
void __ndelay(unsigned long nsecs);

#define udelay(n)	__udelay(n)
#define ndelay(n)	__ndelay(n)

#endif
