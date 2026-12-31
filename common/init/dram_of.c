// SPDX-License-Identifier: GPL-2.0+
/*
 * Read the DRAM size from the devicetree
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <fdtdec.h>
#include <init.h>

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}
