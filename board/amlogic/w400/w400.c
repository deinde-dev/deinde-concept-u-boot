// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 BayLibre, SAS
 * Author: Neil Armstrong <narmstrong@baylibre.com>
 */

#include <dm.h>
#include <env_internal.h>
#include <event.h>
#include <init.h>
#include <net.h>
#include <asm/io.h>
#include <asm/arch/eth.h>

static int w400_set_mac(void)
{
	meson_generate_serial_ethaddr();

	return 0;
}
EVENT_SPY_SIMPLE(EVT_MISC_INIT_R, w400_set_mac);
