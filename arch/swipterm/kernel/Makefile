# SPDX-License-Identifier: GPL-2.0-only
ifdef CONFIG_MACHO
extra-y := vmlinux.macho.o sections.o
else
extra-y := vmlinux.lds
endif

obj-y += head.o process.o stacktrace.o irq.o smp.o time.o setup.o
obj-y += entry.o syscall.o sys.o signal.o ptrace.o traps.o hwcap.o
obj-y += vdso.o vdso-wrap.o
obj-y += vdso/
