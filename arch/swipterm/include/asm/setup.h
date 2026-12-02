/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_SWIPTERM_SETUP_H
#define __ASM_SWIPTERM_SETUP_H

#include <uapi/asm/setup.h>

#include <asm/host.h>

struct seq_file;

extern struct swipterm_boot_params boot_params;

void swipterm_setup(const struct swipterm_boot_params *params);
void swipterm_secondary_start(void);
void smp_init_cpus(void);
void swipterm_timer_cpu_init(void);
void swipterm_vmap_init(void);
void show_cpuinfo_hwcaps(struct seq_file *m);

#endif
