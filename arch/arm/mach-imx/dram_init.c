// SPDX-License-Identifier: GPL-2.0+
/*
 * Read the DRAM size from the DRAM controller
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <init.h>
#include <asm/global_data.h>
#include <asm/mach-imx/sys_proto.h>

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	gd->ram_size = imx_ddr_size();

	return 0;
}
