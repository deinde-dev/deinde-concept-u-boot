// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2021 Collabora Ltd.
 */

#include <asm/arch/sys_proto.h>
#include <env.h>
#include <event.h>

static int imx8mn_smm_s2_setup_usb_boot(void)
{
	if (is_usb_boot()) {
		env_set("bootcmd", "run bootcmd_mfg");
		env_set("bootdelay", "0");
	}

	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_LATE_INIT, imx8mn_smm_s2_setup_usb_boot);
