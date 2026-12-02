/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_ISH_SETUP_H
#define __ASM_ISH_SETUP_H

#include <uapi/asm/setup.h>

#include <asm/host.h>

struct seq_file;

extern struct ish_boot_params boot_params;

void ish_setup(const struct ish_boot_params *params);
void ish_secondary_start(void);
void smp_init_cpus(void);
void ish_timer_cpu_init(void);
void ish_vmap_init(void);
void show_cpuinfo_hwcaps(struct seq_file *m);

#endif
