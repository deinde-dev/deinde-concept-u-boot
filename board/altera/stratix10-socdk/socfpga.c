// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2026 Altera Corporation <www.altera.com>
 */

#include <event.h>
#include <asm/arch/misc.h>

static int stratix10_find_sys_mgr(void)
{
	socfpga_get_sys_mgr_addr();
	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_EARLY_INIT_F, stratix10_find_sys_mgr);
