/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Sandbox's emulated Arm SMC Calling Convention
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __ASM_SANDBOX_SMCCC_H
#define __ASM_SANDBOX_SMCCC_H

#include <linux/arm-smccc.h>

/*
 * Function ID of the one call the emulated monitor provides itself. It
 * answers with 0 in the first result register and the arguments it is given
 * in the rest, so that a test can check that a caller puts its arguments
 * where it says it does. The ID sits in the Service Provider range, which
 * SMCCC leaves to the platform.
 */
#define SANDBOX_SMCCC_FN_ECHO						\
	ARM_SMCCC_CALL_VAL(ARM_SMCCC_FAST_CALL, ARM_SMCCC_SMC_64,	\
			   ARM_SMCCC_OWNER_SIP, 1)

#endif
