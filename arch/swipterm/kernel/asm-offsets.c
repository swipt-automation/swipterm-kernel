// SPDX-License-Identifier: GPL-2.0-only
#include <linux/kbuild.h>
#include <linux/sched.h>

int main(void)
{
	DEFINE(TSK_CTX, offsetof(struct task_struct, thread.ctx));
	DEFINE(PT_REGS_SIZE, sizeof(struct pt_regs));
	return 0;
}
