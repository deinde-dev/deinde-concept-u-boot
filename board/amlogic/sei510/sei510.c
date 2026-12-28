// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2016 BayLibre, SAS
 * Author: Neil Armstrong <narmstrong@baylibre.com>
 */

#include <dm.h>
#include <env.h>
#include <env_internal.h>
#include <event.h>
#include <init.h>
#include <net.h>
#include <asm/io.h>
#include <asm/arch/axg.h>
#include <asm/arch/sm.h>
#include <asm/arch/eth.h>
#include <asm/arch/mem.h>

static int sei510_set_mac_serial(void)
{
	meson_generate_serial_ethaddr();

	env_set("serial#", "AMLG12ASEI510");

	return 0;
}
EVENT_SPY_SIMPLE(EVT_MISC_INIT_R, sei510_set_mac_serial);
