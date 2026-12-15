// SPDX-License-Identifier: GPL-2.0+
/*
 * Emulated RISC-V Supervisor Binary Interface for sandbox
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <asm/sbi.h>
#include <linux/sbi.h>

/**
 * struct sandbox_sbi - What the emulated implementation reports about itself
 *
 * @spec_version: Specification version, or 0 to answer the call with a zero
 *	value, as an implementation older than SBI 0.2 does
 * @impl_id: Implementation ID
 * @impl_version: Implementation version
 */
struct sandbox_sbi {
	long spec_version;
	long impl_id;
	long impl_version;
};

static struct sandbox_sbi sbi = {
	.spec_version	= SANDBOX_SBI_SPEC_VERSION,
	.impl_id	= SANDBOX_SBI_IMPL_ID,
	.impl_version	= SANDBOX_SBI_IMPL_VERSION,
};

void sandbox_sbi_set_impl(long spec_version, long impl_id, long impl_version)
{
	sbi.spec_version = spec_version;
	sbi.impl_id = impl_id;
	sbi.impl_version = impl_version;
}

/**
 * sandbox_sbi_base() - Answer a call to the SBI base extension
 *
 * @fid: Function ID within the extension
 * @arg0: First argument of the call
 * @ret: Returns the error code and the value
 */
static void sandbox_sbi_base(int fid, unsigned long arg0, struct sbiret *ret)
{
	switch (fid) {
	case SBI_EXT_BASE_GET_SPEC_VERSION:
		ret->value = sbi.spec_version;
		break;
	case SBI_EXT_BASE_GET_IMP_ID:
		ret->value = sbi.impl_id;
		break;
	case SBI_EXT_BASE_GET_IMP_VERSION:
		ret->value = sbi.impl_version;
		break;
	case SBI_EXT_BASE_PROBE_EXT:
		/*
		 * The base extension is the only one the emulation answers,
		 * and a probe of anything else reports 0, as the
		 * specification requires of an extension which is not there
		 */
		ret->value = arg0 == SBI_EXT_BASE;
		break;
	case SBI_EXT_BASE_GET_MVENDORID:
	case SBI_EXT_BASE_GET_MARCHID:
	case SBI_EXT_BASE_GET_MIMPID:
		/* there is no machine below sandbox, so each register reads 0 */
		ret->value = 0;
		break;
	default:
		ret->error = SBI_ERR_NOT_SUPPORTED;
		break;
	}
}

/**
 * sbi_ecall() - Make a call to the emulated SBI implementation
 *
 * Sandbox has no machine mode to trap into, so this function is the
 * implementation. It answers the base extension, which every implementation
 * must provide, and tells a caller of any other extension that it is absent.
 *
 * @ext: Extension ID
 * @fid: Function ID within the extension
 * @arg0: First argument of the call
 * @arg1: Second argument of the call
 * @arg2: Third argument of the call
 * @arg3: Fourth argument of the call
 * @arg4: Fifth argument of the call
 * @arg5: Sixth argument of the call
 * Return: error code and value of the call
 */
struct sbiret sbi_ecall(int ext, int fid, unsigned long arg0,
			unsigned long arg1, unsigned long arg2,
			unsigned long arg3, unsigned long arg4,
			unsigned long arg5)
{
	struct sbiret ret = { .error = SBI_SUCCESS, .value = 0 };

	if (ext == SBI_EXT_BASE)
		sandbox_sbi_base(fid, arg0, &ret);
	else
		ret.error = SBI_ERR_NOT_SUPPORTED;

	return ret;
}
