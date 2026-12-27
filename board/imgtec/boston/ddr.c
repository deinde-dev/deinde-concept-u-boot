// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2016 Imagination Technologies
 */

#include <config.h>
#include <event.h>
#include <init.h>
#include <asm/global_data.h>

#include <asm/io.h>

#include "boston-regs.h"

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	u32 ddrconf0 = __raw_readl((uint32_t *)BOSTON_PLAT_DDRCONF0);

	gd->ram_size = (phys_size_t)(ddrconf0 & BOSTON_PLAT_DDRCONF0_SIZE) <<
			30;

	return 0;
}

static int boston_limit_ram_top(void)
{
	DECLARE_GLOBAL_DATA_PTR;

	/* Limit to 256MB, including when 2GB has wrapped around to 0 */
	if (gd->ram_top < CFG_SYS_SDRAM_BASE)
		gd->ram_top = CKSEG0ADDR(256 << 20);
	else
		gd->ram_top = min_t(unsigned long, gd->ram_top,
				    CKSEG0ADDR(256 << 20));

	return 0;
}
EVENT_SPY_SIMPLE(EVT_RAM_TOP, boston_limit_ram_top);
