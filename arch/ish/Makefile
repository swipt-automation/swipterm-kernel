# SPDX-License-Identifier: GPL-2.0-only
UTS_MACHINE := aarch64

# Darwin predefines these as Objective-C qualifiers.
KBUILD_CPPFLAGS += -U__weak -U__strong -U__block -U__nonnull -U__nullable -U__unsafe_unretained

# x18 belongs to Darwin, x28 holds current. The host diverts kernel code at any instruction onto its stack.
KBUILD_CFLAGS += -march=armv8-a -mlittle-endian -mno-outline-atomics
KBUILD_CFLAGS += -ffixed-x18 -ffixed-x27 -ffixed-x28 -mno-red-zone
KBUILD_CFLAGS += -fno-jump-tables
KBUILD_CFLAGS += -fno-asynchronous-unwind-tables -fno-unwind-tables
KBUILD_AFLAGS += -march=armv8-a -mlittle-endian

# The arm64 LL/SC and barrier primitives are shared with arch/arm64.
LINUXINCLUDE += -I$(srctree)/arch

# Only the entry points of <asm/host.h> stay visible to the host. Every section the compiler names itself moves into
# one of the kernel's own, so that the kernel shares no section with the host, and none keeps a name that the linker
# orders by itself instead of by vmlinux.lds.S.
LDFLAGS_vmlinux += $(addprefix -exported_symbol _,ish_kernel_start ish_kernel_irq_replay ish_kernel_async_irq \
	ish_kernel_async_irq_ret)
LDFLAGS_vmlinux += -rename_section __TEXT __text __TEXT __kernel_text
LDFLAGS_vmlinux += -rename_section __TEXT __const __KERNEL __kernel_rodata
LDFLAGS_vmlinux += -rename_section __DATA __const __KERNEL __kernel_rodata
LDFLAGS_vmlinux += -rename_section __TEXT __cstring __KERNEL __kernel_cstring
LDFLAGS_vmlinux += $(foreach n,4 8 16,-rename_section __TEXT __literal$(n) __KERNEL __kernel_lit$(n))
LDFLAGS_vmlinux += -rename_section __DATA __data __KERNEL __kernel_data
LDFLAGS_vmlinux += -rename_section __DATA __bss __KERNEL __kernel_bss
LDFLAGS_vmlinux += -rename_section __DATA __common __KERNEL __kernel_bss
LDFLAGS_vmlinux += -rename_segment __DATA __KERNEL

libs-y += arch/ish/lib/

all: vmlinux

prepare: vdso_prepare
vdso_prepare: prepare0
	$(Q)$(MAKE) $(build)=arch/ish/kernel/vdso \
	include/generated/vdso-offsets.h arch/ish/kernel/vdso/vdso.so
