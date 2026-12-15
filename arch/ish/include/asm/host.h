/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_ISH_HOST_H
#define __ASM_ISH_HOST_H

#ifdef __KERNEL__
#include <linux/types.h>
#else
#include <stdint.h>
#endif

/*
 * vmlinux:
 *   - an archive of Mach-O objects for the program that implements ish_host_*; the kernel's code is the sections
 *     between ish_kernel_text_start and ish_kernel_text_end, its data the __KERNEL segment
 *   - the program sees ish_kernel_* and the section bounds that sections.o defines, such as _stext; the other symbols
 *     of the kernel are private
 *   - the image is outside guest RAM and has no guest physical address
 *
 * Calls to ish_host_*:
 *   - switch from the calling kernel stack to the stack of the CPU's host thread and back, following AAPCS64;
 *     x18 and the vector registers other than d8-d15 are not preserved
 *   - take at most eight arguments, each a pointer or a 32-bit or 64-bit integer
 *   - are only valid on a thread entered through ish_kernel_start or ish_host_cpu_start
 */

#define ISH_HOST_MAX_CPUS 8

#define ISH_IRQ_TIMER (1U << 0)
#define ISH_IRQ_IPI (1U << 1)
#define ISH_IRQ_DEVICE (1U << 2)
#define ISH_IRQ_POLL (1U << 3)

#define ISH_MAP_WRITE (1U << 0)

#ifndef __ASSEMBLY__

/*
 * pending collects ISH_IRQ_* and lines the device interrupt lines behind ISH_IRQ_DEVICE. The host ORs bits
 * in, lines first, the kernel exchanges them with zero, pending first.
 */
struct ish_cpu_irq {
	uint32_t pending;
	uint32_t enabled;
	uint64_t lines;
	uint64_t reserved[14];
};

struct ish_irq_state {
	struct ish_cpu_irq cpu[ISH_HOST_MAX_CPUS];
};

struct ish_boot_params {
	void *ram;
	uint64_t ram_base;
	uint64_t ram_size;
	void *vmalloc;
	uint64_t vmalloc_size;
	struct ish_irq_state *irq;
	/* Guest physical, inside RAM. */
	uint64_t fdt;
	uint64_t counter_frequency;
	uint32_t cpu_count;
	uint32_t reserved;
};

/*
 * Entered on the host thread of CPU 0 with the host stack still active; the kernel switches to its own stack before
 * the first call to ish_host_*.
 */
void ish_kernel_start(const struct ish_boot_params *params);
void ish_kernel_irq_replay(void);
void ish_kernel_async_irq(void);
extern const char ish_kernel_async_irq_ret[];
extern const char ish_kernel_text_start[], ish_kernel_text_end[];

void ish_host_console_write(const void *data, uint64_t length);
uint64_t ish_host_counter(void);
uint64_t ish_host_realtime_ns(void);
void ish_host_random(void *buffer, uint64_t length);

/*
 * Aliases guest RAM into [vmalloc, vmalloc + vmalloc_size). Addresses, offsets and lengths are multiples of 16K.
 * Returns zero or a negative Linux errno.
 */
int32_t ish_host_map(void *address, uint64_t ram_offset, uint64_t length, uint32_t flags);
int32_t ish_host_unmap(void *address, uint64_t length);

/* Enters entry(argument) on a new host thread with SP set to stack. Returns zero or a negative Linux errno. */
int32_t ish_host_cpu_start(uint32_t cpu, void (*entry)(void *argument), void *stack, void *argument);
/* Makes the target's current or next blocking host call return. */
void ish_host_cpu_kick(uint32_t cpu);
/* Returns once pending[cpu] of the calling CPU is nonzero or the CPU is kicked. */
void ish_host_cpu_wait(void);
void ish_host_cpu_exit(void) __attribute__((__noreturn__));

/* One-shot deadline of the calling CPU in counter ticks, UINT64_MAX disarms. Raises ISH_IRQ_TIMER. */
void ish_host_timer_set(uint64_t deadline);

/* Terminates every CPU. */
void ish_host_halt(void) __attribute__((__noreturn__));
void ish_host_restart(void) __attribute__((__noreturn__));

/* Guest physical MMIO, 1, 2, 4 or 8 bytes wide. */
uint64_t ish_host_mmio_read(uint64_t address, uint32_t size);
void ish_host_mmio_write(uint64_t address, uint32_t size, uint64_t value);

/*
 * Must be called when ISH_IRQ_POLL is taken from pending: it collects the interrupts of the calling CPU into
 * pending. el0_run and cpu_wait do so by themselves. Suspending or stopping the machine needs no cooperation, the host
 * preempts the CPUs at any instruction.
 */
void ish_host_irq_poll(void);

/*
 * Lines are the SPI numbers in the device tree. They are level-triggered, start masked and target CPU 0. A line
 * raised on its target CPU is not raised again before ish_host_irq_eoi.
 */
void ish_host_irq_unmask(uint32_t line, uint32_t unmask);
void ish_host_irq_eoi(uint32_t line);
void ish_host_irq_set_target(uint32_t line, uint32_t cpu);

/* Calling CPU only: EL0 stage 1 state, 16K granule and 47-bit addresses. */
void ish_host_set_ttbr0(uint64_t table, uint32_t asid);
void ish_host_tlb_flush_all(void);
void ish_host_tlb_flush_asid(uint32_t asid);
void ish_host_tlb_flush_range(uint32_t asid, uint64_t start, uint64_t length);

/* All CPUs: discards EL0 code decoded or compiled from the physical range. */
void ish_host_icache_flush(uint64_t address, uint64_t length);

#endif

#endif
