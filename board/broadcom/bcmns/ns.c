// SPDX-License-Identifier: GPL-2.0+
/*
 * Broadcom Northstar generic board set-up code
 * Copyright (C) 2023 Linus Walleij <linus.walleij@linaro.org>
 */

#include <dm.h>
#include <event.h>
#include <init.h>
#include <log.h>
#include <ram.h>
#include <serial.h>
#include <asm/io.h>
#include <asm/armv7m.h>

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

void reset_cpu(void)
{
}

static int bcmns_show_cpu(void)
{
	printf("BCMNS Northstar SoC\n");
	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_DISPLAY_CPUINFO_SOC, EVT_SHOW_CPU_INFO,
		    bcmns_show_cpu);

int ft_board_setup(void *fdt, struct bd_info *bd)
{
	printf("Northstar board setup: DTB at 0x%08lx\n", (ulong)fdt);
	return 0;
}
