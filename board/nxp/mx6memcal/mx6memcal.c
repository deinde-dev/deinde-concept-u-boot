// SPDX-License-Identifier: GPL-2.0+
/*
 * mx6memcal board support - provides a minimal, UART-only
 * U-Boot that's capable of running a memory test.
 *
 * Copyright (C) 2016 Nelson Integration, LLC
 * Author: Eric Nelson <eric@nelint.com>
 */

#include <event.h>
#include <asm/arch/sys_proto.h>

static int mx6memcal_show_board(void)
{
	puts("Board: mx6memcal\n");
	return 0;
}
EVENT_SPY_SIMPLE(EVT_SHOW_BOARD_INFO, mx6memcal_show_board);
