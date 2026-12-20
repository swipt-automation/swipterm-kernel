# SPDX-License-Identifier: GPL-2.0-only
KBUILD_DEFCONFIG := container_defconfig
UTS_MACHINE := aarch64

# x18 belongs to Darwin, x28 holds current.
KBUILD_CFLAGS += -march=armv8-a -mlittle-endian -mno-outline-atomics
KBUILD_CFLAGS += -ffixed-x18 -ffixed-x27 -ffixed-x28
KBUILD_CFLAGS += -fno-jump-tables
KBUILD_CFLAGS += -fno-asynchronous-unwind-tables -fno-unwind-tables
KBUILD_AFLAGS += -march=armv8-a -mlittle-endian

# The arm64 LL/SC and barrier primitives are shared with arch/arm64.
LINUXINCLUDE += -I$(srctree)/arch

ifdef CONFIG_MACHO
# Darwin predefines these as Objective-C qualifiers.
KBUILD_CPPFLAGS += -U__weak -U__strong -U__block -U__nonnull -U__nullable -U__unsafe_unretained

KBUILD_CFLAGS += -mno-red-zone

# Only the entry points of <asm/host.h> stay visible to the host. Every section the compiler names itself moves into
# one of the kernel's own, so that the kernel shares no section with the host, and none keeps a name that the linker
# orders by itself instead of by vmlinux.macho.S.
LDFLAGS_vmlinux += $(addprefix -exported_symbol _,swipterm_kernel_start swipterm_kernel_irq_replay swipterm_kernel_async_irq \
	swipterm_kernel_async_irq_ret)
LDFLAGS_vmlinux += -rename_section __TEXT __text __TEXT __kernel_text
LDFLAGS_vmlinux += -rename_section __TEXT __const __KERNEL __kernel_rodata
LDFLAGS_vmlinux += -rename_section __DATA __const __KERNEL __kernel_rodata
LDFLAGS_vmlinux += -rename_section __TEXT __cstring __KERNEL __kernel_cstring
LDFLAGS_vmlinux += $(foreach n,4 8 16,-rename_section __TEXT __literal$(n) __KERNEL __kernel_lit$(n))
LDFLAGS_vmlinux += -rename_section __DATA __data __KERNEL __kernel_data
LDFLAGS_vmlinux += -rename_section __DATA __bss __KERNEL __kernel_bss
LDFLAGS_vmlinux += -rename_section __DATA __common __KERNEL __kernel_bss
LDFLAGS_vmlinux += -rename_segment __DATA __KERNEL
else
KBUILD_CFLAGS += -fno-pic -mcmodel=small
LDFLAGS_vmlinux += --emit-relocs --no-relax --unresolved-symbols=ignore-all -z max-page-size=16384
endif

libs-y += arch/swipterm/lib/

all: vmlinux

prepare: vdso_prepare
vdso_prepare: prepare0
	$(Q)$(MAKE) $(build)=arch/swipterm/kernel/vdso \
	include/generated/vdso-offsets.h arch/swipterm/kernel/vdso/vdso.so
