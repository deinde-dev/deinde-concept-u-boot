// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2025 NXP
 */

#include <event.h>
#include <asm/gpio.h>
#include <asm/arch/clock.h>
#include <asm/arch/sys_proto.h>

int board_init(void)
{
	/* Power on mcores when using rpmsg cfg */
	power_on_mcore("mx95evkrpmsg");

	return 0;
}

static int imx95_evk_setup_mmc_env(void)
{
	if (IS_ENABLED(CONFIG_ENV_IS_IN_MMC))
		board_late_mmc_env_init();

	return 0;
}
EVENT_SPY_SIMPLE(EVT_BOARD_LATE_INIT, imx95_evk_setup_mmc_env);

#if IS_ENABLED(CONFIG_OF_BOARD_FIXUP)
int board_fix_fdt(void *fdt)
{
	/* Remove nodes based on fuses. */
	return imx9_uboot_fixup_by_fuse(fdt);
}
#endif
