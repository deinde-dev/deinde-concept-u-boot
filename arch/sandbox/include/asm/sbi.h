/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Sandbox's emulated RISC-V Supervisor Binary Interface
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __ASM_SANDBOX_SBI_H
#define __ASM_SANDBOX_SBI_H

#include <linux/sbi.h>

/* SBI 2.0, the version of the specification the emulation follows */
#define SANDBOX_SBI_SPEC_VERSION	0x02000000

/*
 * Implementation ID. The specification assigns one to each real
 * implementation and sandbox is none of them, so this is a value outside the
 * assigned range: the sbi command reports it as unknown.
 */
#define SANDBOX_SBI_IMPL_ID		0x5342

/* Version of the emulation itself, reported as the implementation version */
#define SANDBOX_SBI_IMPL_VERSION	0x00010000

/**
 * sandbox_sbi_set_impl() - Set what the emulated implementation reports
 *
 * The values are returned by the base-extension calls which ask about the
 * implementation. A test can use this to pose as a particular SBI
 * implementation, or as none at all, and must put the three defaults back
 * afterwards.
 *
 * @spec_version: Specification version to report, or 0 for an implementation
 *	which does not answer the call at all
 * @impl_id: Implementation ID to report
 * @impl_version: Implementation version to report
 */
void sandbox_sbi_set_impl(long spec_version, long impl_id, long impl_version);

#endif
