// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2020 Synopsys, Inc. All rights reserved.
 */

#include <event.h>
#include <init.h>
#include <dm/device.h>
#include <virtio_types.h>
#include <virtio.h>

static int nsim_init_virtio(void)
{
	/*
	 * Make sure virtio bus is enumerated so that peripherals
	 * on the virtio bus can be discovered by their drivers
	 */
	virtio_init();

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_BOARD_EARLY_INIT_R, EVT_BOARD_EARLY_INIT_R,
		    nsim_init_virtio);

static int nsim_show_board(void)
{
	printf("Board: ARC virtual or prototyping platform\n");
	return 0;
}
EVENT_SPY_SIMPLE(EVT_SHOW_BOARD_INFO, nsim_show_board);
