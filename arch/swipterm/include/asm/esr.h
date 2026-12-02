/* SPDX-License-Identifier: GPL-2.0-only */
#ifndef __ASM_ESR_H
#define __ASM_ESR_H

#include <linux/bits.h>

#define ESR_ELx_EC_UNKNOWN	0x00
#define ESR_ELx_EC_WFx		0x01
#define ESR_ELx_EC_SVC64	0x15
#define ESR_ELx_EC_SYS64	0x18
#define ESR_ELx_EC_IABT_LOW	0x20
#define ESR_ELx_EC_PC_ALIGN	0x22
#define ESR_ELx_EC_DABT_LOW	0x24
#define ESR_ELx_EC_SP_ALIGN	0x26
#define ESR_ELx_EC_MOPS		0x27
#define ESR_ELx_EC_FP_EXC64	0x2C
#define ESR_ELx_EC_SOFTSTP_LOW	0x32
#define ESR_ELx_EC_BRK64	0x3C

#define ESR_ELx_EC_SHIFT	26
#define ESR_ELx_EC_MASK		GENMASK(31, 26)
#define ESR_ELx_EC(esr)		(((esr) & ESR_ELx_EC_MASK) >> ESR_ELx_EC_SHIFT)

#define ESR_ELx_IL		BIT(25)
#define ESR_ELx_FnV		BIT(10)
#define ESR_ELx_CM		BIT(8)
#define ESR_ELx_WNR		BIT(6)
#define ESR_ELx_FSC		0x3F
#define ESR_ELx_FSC_FAULT	0x04

#define ESR_ELx_MOPS_ISS_MEM_INST	BIT(24)
#define ESR_ELx_MOPS_ISS_FROM_EPILOGUE	BIT(18)
#define ESR_ELx_MOPS_ISS_WRONG_OPTION	BIT(17)
#define ESR_ELx_MOPS_ISS_OPTION_A	BIT(16)
#define ESR_ELx_MOPS_ISS_DESTREG(esr)	(((esr) >> 10) & 0x1f)
#define ESR_ELx_MOPS_ISS_SRCREG(esr)	(((esr) >> 5) & 0x1f)
#define ESR_ELx_MOPS_ISS_SIZEREG(esr)	((esr) & 0x1f)

#define ESR_ELx_FP_EXC_TFV	BIT(23)
#define FPEXC_IOF		BIT(0)
#define FPEXC_DZF		BIT(1)
#define FPEXC_OFF		BIT(2)
#define FPEXC_UFF		BIT(3)
#define FPEXC_IXF		BIT(4)

#endif
