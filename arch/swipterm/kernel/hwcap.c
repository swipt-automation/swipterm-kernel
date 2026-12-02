// SPDX-License-Identifier: GPL-2.0-only
#include <linux/bitfield.h>
#include <linux/cache.h>
#include <linux/init.h>
#include <linux/kernel.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>

#include <asm/el0.h>
#include <asm/hwcap.h>
#include <asm/setup.h>

#define ID_REG(crm, op2)	((3U << 19) | ((crm) << 8) | ((op2) << 5))
#define FIELD4(shift)		GENMASK_ULL((shift) + 3, (shift))

#define ID_MIDR			ID_REG(0, 0)
#define ID_MPIDR		ID_REG(0, 5)
#define ID_REVIDR		ID_REG(0, 6)
#define ID_AA64PFR0		ID_REG(4, 0)
#define ID_AA64PFR1		ID_REG(4, 1)
#define ID_AA64ISAR0		ID_REG(6, 0)
#define ID_AA64ISAR1		ID_REG(6, 1)
#define ID_AA64ISAR2		ID_REG(6, 2)
#define ID_AA64MMFR0		ID_REG(7, 0)
#define ID_AA64MMFR1		ID_REG(7, 1)
#define ID_AA64MMFR2		ID_REG(7, 2)

#define MPIDR_SAFE_VAL		(BIT_ULL(31))

unsigned long elf_hwcap[2] __ro_after_init;

static struct {
	u32 reg;
	u64 visible;
	u64 fixed;
	u64 value;
} id_regs[] __ro_after_init = {
	{ ID_AA64PFR0, FIELD4(16) | FIELD4(20) | FIELD4(48), 0x11 },
	{ ID_AA64PFR1, FIELD4(4) },
	{ ID_AA64ISAR0, ~(FIELD4(0) | FIELD4(24) | FIELD4(56)) },
	{ ID_AA64ISAR1, FIELD4(0) | FIELD4(12) | FIELD4(16) | FIELD4(20) |
			FIELD4(32) | FIELD4(36) | FIELD4(44) | FIELD4(48) |
			FIELD4(52) },
	{ ID_AA64ISAR2, FIELD4(0) | FIELD4(4) | FIELD4(16) | FIELD4(20) |
			FIELD4(48) | FIELD4(52) },
	{ ID_AA64MMFR0, FIELD4(60) },
	{ ID_AA64MMFR1, FIELD4(44) },
	{ ID_AA64MMFR2, FIELD4(32) },
};

static const struct {
	u32 reg;
	u8 shift;
	u8 min;
	bool is_signed;
	u8 word;
	unsigned long cap;
	const char *name;
} hwcaps[] = {
	{ ID_AA64ISAR0, 4, 1, false, 0, HWCAP_AES, "aes" },
	{ ID_AA64ISAR0, 4, 2, false, 0, HWCAP_PMULL, "pmull" },
	{ ID_AA64ISAR0, 8, 1, false, 0, HWCAP_SHA1, "sha1" },
	{ ID_AA64ISAR0, 12, 1, false, 0, HWCAP_SHA2, "sha2" },
	{ ID_AA64ISAR0, 12, 2, false, 0, HWCAP_SHA512, "sha512" },
	{ ID_AA64ISAR0, 16, 1, false, 0, HWCAP_CRC32, "crc32" },
	{ ID_AA64ISAR0, 20, 2, false, 0, HWCAP_ATOMICS, "atomics" },
	{ ID_AA64ISAR0, 20, 3, false, 1, HWCAP2_LSE128, "lse128" },
	{ ID_AA64ISAR0, 28, 1, false, 0, HWCAP_ASIMDRDM, "asimdrdm" },
	{ ID_AA64ISAR0, 32, 1, false, 0, HWCAP_SHA3, "sha3" },
	{ ID_AA64ISAR0, 36, 1, false, 0, HWCAP_SM3, "sm3" },
	{ ID_AA64ISAR0, 40, 1, false, 0, HWCAP_SM4, "sm4" },
	{ ID_AA64ISAR0, 44, 1, false, 0, HWCAP_ASIMDDP, "asimddp" },
	{ ID_AA64ISAR0, 48, 1, false, 0, HWCAP_ASIMDFHM, "asimdfhm" },
	{ ID_AA64ISAR0, 52, 1, false, 0, HWCAP_FLAGM, "flagm" },
	{ ID_AA64ISAR0, 52, 2, false, 1, HWCAP2_FLAGM2, "flagm2" },
	{ ID_AA64ISAR0, 60, 1, false, 1, HWCAP2_RNG, "rng" },
	{ ID_AA64PFR0, 16, 0, true, 0, HWCAP_FP, "fp" },
	{ ID_AA64PFR0, 16, 1, true, 0, HWCAP_FPHP, "fphp" },
	{ ID_AA64PFR0, 20, 0, true, 0, HWCAP_ASIMD, "asimd" },
	{ ID_AA64PFR0, 20, 1, true, 0, HWCAP_ASIMDHP, "asimdhp" },
	{ ID_AA64PFR0, 48, 1, false, 0, HWCAP_DIT, "dit" },
	{ ID_AA64PFR1, 4, 2, false, 0, HWCAP_SSBS, "ssbs" },
	{ ID_AA64ISAR1, 0, 1, false, 0, HWCAP_DCPOP, "dcpop" },
	{ ID_AA64ISAR1, 0, 2, false, 1, HWCAP2_DCPODP, "dcpodp" },
	{ ID_AA64ISAR1, 12, 1, false, 0, HWCAP_JSCVT, "jscvt" },
	{ ID_AA64ISAR1, 16, 1, false, 0, HWCAP_FCMA, "fcma" },
	{ ID_AA64ISAR1, 20, 1, false, 0, HWCAP_LRCPC, "lrcpc" },
	{ ID_AA64ISAR1, 20, 2, false, 0, HWCAP_ILRCPC, "ilrcpc" },
	{ ID_AA64ISAR1, 20, 3, false, 1, HWCAP2_LRCPC3, "lrcpc3" },
	{ ID_AA64ISAR1, 32, 1, false, 1, HWCAP2_FRINT, "frint" },
	{ ID_AA64ISAR1, 36, 1, false, 0, HWCAP_SB, "sb" },
	{ ID_AA64ISAR1, 44, 1, false, 1, HWCAP2_BF16, "bf16" },
	{ ID_AA64ISAR1, 44, 2, false, 1, HWCAP2_EBF16, "ebf16" },
	{ ID_AA64ISAR1, 48, 1, false, 1, HWCAP2_DGH, "dgh" },
	{ ID_AA64ISAR1, 52, 1, false, 1, HWCAP2_I8MM, "i8mm" },
	{ ID_AA64ISAR2, 0, 2, false, 1, HWCAP2_WFXT, "wfxt" },
	{ ID_AA64ISAR2, 4, 1, false, 1, HWCAP2_RPRES, "rpres" },
	{ ID_AA64ISAR2, 16, 1, false, 1, HWCAP2_MOPS, "mops" },
	{ ID_AA64ISAR2, 20, 1, false, 1, HWCAP2_HBC, "hbc" },
	{ ID_AA64ISAR2, 48, 1, false, 1, HWCAP2_RPRFM, "rprfm" },
	{ ID_AA64ISAR2, 52, 1, false, 1, HWCAP2_CSSC, "cssc" },
	{ ID_AA64MMFR0, 60, 1, false, 1, HWCAP2_ECV, "ecv" },
	{ ID_AA64MMFR1, 44, 1, false, 1, HWCAP2_AFP, "afp" },
	{ ID_AA64MMFR2, 32, 1, false, 0, HWCAP_USCAT, "uscat" },
};

static bool id_reg_value(u32 reg, u64 *value)
{
	for (int i = 0; i < ARRAY_SIZE(id_regs); i++) {
		if (id_regs[i].reg == reg) {
			*value = id_regs[i].value;
			return true;
		}
	}
	return false;
}

static int __init hwcap_init(void)
{
	u64 value;

	for (int i = 0; i < ARRAY_SIZE(id_regs); i++)
		id_regs[i].value = (swipterm_host_id_register(id_regs[i].reg) &
				    id_regs[i].visible) | id_regs[i].fixed;

	for (int i = 0; i < ARRAY_SIZE(hwcaps); i++) {
		int field;

		if (!id_reg_value(hwcaps[i].reg, &value))
			continue;
		field = (value >> hwcaps[i].shift) & 0xf;
		if (hwcaps[i].is_signed)
			field = sign_extend32(field, 3);
		if (field >= hwcaps[i].min)
			elf_hwcap[hwcaps[i].word] |= hwcaps[i].cap;
	}

	elf_hwcap[0] |= HWCAP_EVTSTRM | HWCAP_CPUID;
	return 0;
}
core_initcall(hwcap_init);

static const char *hwcap_name(unsigned int word, unsigned long cap)
{
	if (word == 0 && cap == HWCAP_EVTSTRM)
		return "evtstrm";
	if (word == 0 && cap == HWCAP_CPUID)
		return "cpuid";
	for (int i = 0; i < ARRAY_SIZE(hwcaps); i++)
		if (hwcaps[i].word == word && hwcaps[i].cap == cap)
			return hwcaps[i].name;
	return NULL;
}

void show_cpuinfo_hwcaps(struct seq_file *m)
{
	u32 midr = swipterm_host_id_register(ID_MIDR);
	int bit;

	seq_puts(m, "Features\t:");
	for (int word = 0; word < ARRAY_SIZE(elf_hwcap); word++)
		for_each_set_bit(bit, &elf_hwcap[word], BITS_PER_LONG)
			seq_printf(m, " %s", hwcap_name(word, BIT(bit)));
	seq_printf(m, "\nCPU implementer\t: 0x%02x\n", midr >> 24);
	seq_puts(m, "CPU architecture: 8\n");
	seq_printf(m, "CPU variant\t: 0x%x\n", (midr >> 20) & 0xf);
	seq_printf(m, "CPU part\t: 0x%03x\n", (midr >> 4) & 0xfff);
	seq_printf(m, "CPU revision\t: %d\n", midr & 0xf);
}

bool el0_emulate_mrs(struct pt_regs *regs)
{
	u32 insn, reg, rt, crm;
	u64 value = 0;

	if (get_user(insn, (u32 __user *)regs->pc))
		return false;

	if ((insn & 0xfff00000) != 0xd5300000)
		return false;

	reg = insn & GENMASK(20, 5);
	rt = insn & 0x1f;
	crm = (reg >> 8) & 0xf;

	if ((reg & ~(GENMASK(11, 8) | GENMASK(7, 5))) != (3U << 19) ||
	    crm == 1 || crm > 7)
		return false;

	if (crm == 0) {
		switch (reg) {
		case ID_MIDR:
			value = swipterm_host_id_register(reg);
			break;
		case ID_MPIDR:
			value = MPIDR_SAFE_VAL;
			break;
		case ID_REVIDR:
			break;
		default:
			return false;
		}
	} else {
		id_reg_value(reg, &value);
	}

	if (rt != 31)
		regs->regs[rt] = value;
	regs->pc += 4;
	user_fastforward_single_step(current);
	return true;
}
