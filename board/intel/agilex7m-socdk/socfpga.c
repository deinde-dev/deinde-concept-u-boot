// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2025 Altera Corporation <www.altera.com>
 */

#include <asm/arch/misc.h>

static int agilex7m_find_sys_mgr(void)
{
	socfpga_get_sys_mgr_addr();
	return 0;
}

int board_early_init_f(void)
{
	return agilex7m_find_sys_mgr();
}
