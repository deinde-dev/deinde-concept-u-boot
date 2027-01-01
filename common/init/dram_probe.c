// SPDX-License-Identifier: GPL-2.0+
/*
 * Find the DRAM size by checking which addresses work
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <config.h>
#include <init.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	gd->ram_size = get_ram_size((void *)CFG_SYS_SDRAM_BASE,
				    CFG_SYS_SDRAM_SIZE);

	return 0;
}
