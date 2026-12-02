/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_SPINLOCK_H
#define __ASM_SPINLOCK_H

#include <asm/qspinlock.h>
#include <asm/qrwlock.h>

#define smp_mb__after_spinlock()	smp_mb()

#endif
