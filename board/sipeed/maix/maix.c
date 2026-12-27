// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2019-20 Sean Anderson <seanga2@gmail.com>
 */

#include <config.h>
#include <clk.h>
#include <dm.h>
#include <event.h>
#include <fdt_support.h>
#include <asm/io.h>

phys_size_t get_effective_memsize(void)
{
	return CFG_SYS_SDRAM_SIZE;
}

static int sram_init(void)
{
	int ret, i;
	const char * const banks[] = { "sram0", "sram1", "aisram" };
	ofnode memory;
	struct clk clk;

	/* Enable RAM clocks */
	memory = ofnode_by_compatible(ofnode_null(), "canaan,k210-sram");
	if (ofnode_equal(memory, ofnode_null()))
		return -ENOENT;

	for (i = 0; i < ARRAY_SIZE(banks); i++) {
		ret = clk_get_by_name_nodev(memory, banks[i], &clk);
		if (ret)
			continue;

		ret = clk_enable(&clk);
		if (ret)
			return ret;
	}

	return 0;
}

static int maix_init_sram(void)
{
	return sram_init();
}
EVENT_SPY_SIMPLE_IF(CONFIG_BOARD_EARLY_INIT_F, EVT_BOARD_EARLY_INIT_F,
		    maix_init_sram);
