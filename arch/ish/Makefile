# SPDX-License-Identifier: GPL-2.0-only
UTS_MACHINE := aarch64

# x18 belongs to Darwin, x28 holds current.
KBUILD_CFLAGS += -march=armv8-a -mlittle-endian -mno-outline-atomics
KBUILD_CFLAGS += -ffixed-x18 -ffixed-x27 -ffixed-x28
KBUILD_CFLAGS += -fno-pic -mcmodel=small -fno-jump-tables
KBUILD_CFLAGS += -fno-asynchronous-unwind-tables -fno-unwind-tables
KBUILD_AFLAGS += -march=armv8-a -mlittle-endian

# The arm64 LL/SC and barrier primitives are shared with arch/arm64.
LINUXINCLUDE += -I$(srctree)/arch

# The Mach-O converter consumes the link-time relocations.
LDFLAGS_vmlinux += --emit-relocs --no-relax --unresolved-symbols=ignore-all -z max-page-size=16384

libs-y += arch/ish/lib/

all: vmlinux

prepare: vdso_prepare
vdso_prepare: prepare0
	$(Q)$(MAKE) $(build)=arch/ish/kernel/vdso \
	include/generated/vdso-offsets.h arch/ish/kernel/vdso/vdso.so
