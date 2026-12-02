/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_HWCAP_H
#define __ASM_HWCAP_H

#include <uapi/asm/hwcap.h>

#ifndef __ASSEMBLY__
extern unsigned long elf_hwcap[2];

#define ELF_HWCAP	(elf_hwcap[0])
#define ELF_HWCAP2	(elf_hwcap[1])
#endif

#endif
