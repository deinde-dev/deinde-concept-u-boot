// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated Arm SMC Calling Convention for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <asm/smccc.h>
#include <linux/arm-smccc.h>
#include <linux/compiler.h>
#include <linux/string.h>

/**
 * sandbox_smccc_monitor() - Answer a call to the emulated secure monitor
 *
 * @a0: Function ID
 * @a1: First argument of the call
 * @a2: Second argument of the call
 * @a3: Third argument of the call
 * @res: Returns the first four result registers
 *
 * Sandbox runs no firmware, so this function is the monitor. It provides the
 * two calls which SMCCC requires of every implementation, plus
 * %SANDBOX_SMCCC_FN_ECHO, and gives every other function ID the reply a
 * monitor owes for a call it does not implement.
 */
static void sandbox_smccc_monitor(unsigned long a0, unsigned long a1,
				  unsigned long a2, unsigned long a3,
				  struct arm_smccc_res *res)
{
	res->a1 = 0;
	res->a2 = 0;
	res->a3 = 0;

	switch (a0) {
	case ARM_SMCCC_VERSION:
		res->a0 = ARM_SMCCC_VERSION_1_2;
		break;
	case ARM_SMCCC_ARCH_FEATURES:
		res->a0 = (a1 == ARM_SMCCC_VERSION ||
			   a1 == ARM_SMCCC_ARCH_FEATURES ||
			   a1 == SANDBOX_SMCCC_FN_ECHO) ?
			0 : ARM_SMCCC_RET_NOT_SUPPORTED;
		break;
	case SANDBOX_SMCCC_FN_ECHO:
		res->a0 = 0;
		res->a1 = a1;
		res->a2 = a2;
		res->a3 = a3;
		break;
	default:
		res->a0 = ARM_SMCCC_RET_NOT_SUPPORTED;
		break;
	}
}

asmlinkage void __arm_smccc_smc(unsigned long a0, unsigned long a1,
				unsigned long a2, unsigned long a3,
				unsigned long a4, unsigned long a5,
				unsigned long a6, unsigned long a7,
				struct arm_smccc_res *res,
				struct arm_smccc_quirk *quirk)
{
	sandbox_smccc_monitor(a0, a1, a2, a3, res);
}

asmlinkage void __arm_smccc_hvc(unsigned long a0, unsigned long a1,
				unsigned long a2, unsigned long a3,
				unsigned long a4, unsigned long a5,
				unsigned long a6, unsigned long a7,
				struct arm_smccc_res *res,
				struct arm_smccc_quirk *quirk)
{
	/* there is no hypervisor below sandbox, so nothing is implemented */
	res->a0 = ARM_SMCCC_RET_NOT_SUPPORTED;
	res->a1 = 0;
	res->a2 = 0;
	res->a3 = 0;
}

asmlinkage void arm_smccc_1_2_smc(const struct arm_smccc_1_2_regs *args,
				  struct arm_smccc_1_2_regs *res)
{
	struct arm_smccc_res small;

	if (args->a0 == SANDBOX_SMCCC_FN_ECHO) {
		*res = *args;
		res->a0 = 0;
		return;
	}

	sandbox_smccc_monitor(args->a0, args->a1, args->a2, args->a3, &small);
	memset(res, '\0', sizeof(*res));
	res->a0 = small.a0;
	res->a1 = small.a1;
	res->a2 = small.a2;
	res->a3 = small.a3;
}
