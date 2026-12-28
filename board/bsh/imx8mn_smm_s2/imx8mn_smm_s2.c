// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2021 Collabora Ltd.
 */

#include <asm/arch/sys_proto.h>
#include <env.h>

static int imx8mn_smm_s2_setup_usb_boot(void)
{
	if (is_usb_boot()) {
		env_set("bootcmd", "run bootcmd_mfg");
		env_set("bootdelay", "0");
	}

	return 0;
}

int board_late_init(void)
{
	return imx8mn_smm_s2_setup_usb_boot();
}
