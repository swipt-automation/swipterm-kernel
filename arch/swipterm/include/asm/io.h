/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_IO_H
#define __ASM_IO_H

#include <linux/types.h>

#include <asm/host.h>
#include <asm/page.h>

/* Device registers are host calls; an __iomem cookie is its physical address. */
static inline void __iomem *ioremap(phys_addr_t pa, size_t size)
{
	return (void __iomem *)(unsigned long)pa;
}
#define ioremap ioremap
#define ioremap_wc ioremap
#define ioremap_np ioremap

static inline void iounmap(volatile void __iomem *addr)
{
}
#define iounmap iounmap

#define __RAW_IO(sfx, type)						\
static inline type __raw_read##sfx(const volatile void __iomem *addr)	\
{									\
	return swipterm_host_mmio_read((__force unsigned long)addr,	\
				       sizeof(type));			\
}									\
static inline void __raw_write##sfx(type val, volatile void __iomem *addr) \
{									\
	swipterm_host_mmio_write((__force unsigned long)addr,		\
				 sizeof(type), val);			\
}
__RAW_IO(b, u8)
__RAW_IO(w, u16)
__RAW_IO(l, u32)
__RAW_IO(q, u64)
#undef __RAW_IO

#define __raw_readb __raw_readb
#define __raw_readw __raw_readw
#define __raw_readl __raw_readl
#define __raw_readq __raw_readq
#define __raw_writeb __raw_writeb
#define __raw_writew __raw_writew
#define __raw_writel __raw_writel
#define __raw_writeq __raw_writeq

static inline phys_addr_t virt_to_phys(const volatile void *addr)
{
	return __pa(addr);
}
#define virt_to_phys virt_to_phys

static inline void *phys_to_virt(phys_addr_t pa)
{
	return __va(pa);
}
#define phys_to_virt phys_to_virt

/* There is no port I/O space. */
#define PCI_IOBASE	((void __iomem *)PAGE_SIZE)

#include <asm-generic/io.h>

#endif
