/* SPDX-License-Identifier: GPL-2.0 */
#ifndef __ASM_MMAN_H__
#define __ASM_MMAN_H__

#include <uapi/asm/mman.h>

bool swipterm_page_compat_mdwe_exempt(void);
#define arch_map_deny_write_exec_exempt	swipterm_page_compat_mdwe_exempt

#endif
