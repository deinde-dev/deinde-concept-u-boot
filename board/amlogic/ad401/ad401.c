// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2023 SberDevices, Inc.
 * Author: Igor Prusov <ivprusov@sberdevices.ru>
 */

#include <event.h>
#include <init.h>
#include <asm/arch/eth.h>

static int ad401_set_mac(void)
{
	meson_generate_serial_ethaddr();

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_MISC_INIT_R, EVT_MISC_INIT_R, ad401_set_mac);
