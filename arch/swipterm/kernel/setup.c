// SPDX-License-Identifier: GPL-2.0-only
#include <linux/console.h>
#include <linux/delay.h>
#include <linux/init.h>
#include <linux/initrd.h>
#include <linux/libfdt.h>
#include <linux/memblock.h>
#include <linux/mm.h>
#include <linux/of_fdt.h>
#include <linux/random.h>
#include <linux/seq_file.h>
#include <linux/start_kernel.h>

#include <asm/host.h>
#include <asm/pgtable.h>
#include <asm/sections.h>
#include <asm/setup.h>
#include <asm/thread_info.h>

struct swipterm_boot_params boot_params __ro_after_init;

/* Runs on init_task's stack before any other kernel code. */
asmlinkage void __init swipterm_setup(const struct swipterm_boot_params *params)
{
	struct thread_info *ti = task_thread_info(&init_task);

	boot_params = *params;
	ti->irq = &boot_params.irq->cpu[0];

	swipterm_page_offset = (unsigned long)params->ram;
	swipterm_phys_offset = params->ram_base;
	swipterm_vmalloc_start = (unsigned long)params->vmalloc;
	swipterm_vmalloc_end = swipterm_vmalloc_start + params->vmalloc_size;
}

static void host_console_write(struct console *con, const char *s,
			       unsigned int count)
{
	swipterm_host_console_write(s, count);
}

/* CON_ENABLED keeps it registered next to the console on the command line. */
static struct console host_console = {
	.name	= "swipterm",
	.write	= host_console_write,
	.flags	= CON_PRINTBUFFER | CON_ANYTIME | CON_ENABLED,
	.index	= -1,
};

void __init setup_arch(char **cmdline_p)
{
	u8 seed[32];

	setup_initial_init_mm(_stext, _etext, _edata, _end);

	if (!early_init_dt_scan(__va(boot_params.fdt), boot_params.fdt))
		panic("Invalid device tree\n");
	*cmdline_p = boot_command_line;
	parse_early_param();
	register_console(&host_console);

	memblock_reserve(__pa(initial_boot_params),
			 fdt_totalsize(initial_boot_params));
	early_init_fdt_scan_reserved_mem();
	if (initrd_start)
		memblock_reserve(__pa(initrd_start), initrd_end - initrd_start);

	swipterm_vmap_init();
	paging_init();
	unflatten_device_tree();
	smp_init_cpus();

	swipterm_host_random(seed, sizeof(seed));
	add_bootloader_randomness(seed, sizeof(seed));
	memzero_explicit(seed, sizeof(seed));
}

static int c_show(struct seq_file *m, void *v)
{
	unsigned int cpu;

	for_each_online_cpu(cpu) {
		seq_printf(m, "processor\t: %u\n", cpu);
		seq_printf(m, "BogoMIPS\t: %lu.%02lu\n",
			   loops_per_jiffy / (500000UL / HZ),
			   loops_per_jiffy / (5000UL / HZ) % 100);
		show_cpuinfo_hwcaps(m);
		seq_puts(m, "\n");
	}
	return 0;
}

static void *c_start(struct seq_file *m, loff_t *pos)
{
	return *pos < 1 ? (void *)1 : NULL;
}

static void *c_next(struct seq_file *m, void *v, loff_t *pos)
{
	++*pos;
	return NULL;
}

static void c_stop(struct seq_file *m, void *v)
{
}

const struct seq_operations cpuinfo_op = {
	.start	= c_start,
	.next	= c_next,
	.stop	= c_stop,
	.show	= c_show,
};
