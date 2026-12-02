/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_PERCPU_H
#define __ASM_PERCPU_H

#include <asm/current.h>
#include <asm/thread_info.h>

#define __my_cpu_offset (((struct thread_info *)get_current())->cpu_offset)

#include <asm-generic/percpu.h>

#endif
