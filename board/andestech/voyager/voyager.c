// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2025 Andes Technology Corporation
 * Randolph Lin, Andes Technology Corporation <randolph@andestech.com>
 */

#include <asm/csr.h>
#include <asm/sbi.h>
#include <config.h>
#include <cpu_func.h>
#include <dm.h>
#include <env.h>
#include <event.h>
#include <fdtdec.h>
#include <flash.h>
#include <image.h>
#include <init.h>
#include <linux/io.h>
#include <net.h>
#include <spl.h>

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

#ifdef CONFIG_SPL_BOARD_INIT
void spl_board_init(void)
{
	/* enable andes-l2 cache */
	if (!IS_ENABLED(CONFIG_SYS_DCACHE_OFF))
		enable_caches();
}
#endif

static int voyager_enable_caches(void)
{
	/* enable andes-l2 cache */
	if (!IS_ENABLED(CONFIG_SYS_DCACHE_OFF))
		enable_caches();

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_BOARD_EARLY_INIT_R, EVT_BOARD_EARLY_INIT_R,
		    voyager_enable_caches);

#ifdef CONFIG_SPL
void board_boot_order(u32 *spl_boot_list)
{
	u8 i;
	u32 boot_devices[] = {
#ifdef CONFIG_SPL_RAM_SUPPORT
		BOOT_DEVICE_RAM,
#endif
#ifdef CONFIG_SPL_MMC
		BOOT_DEVICE_MMC1,
#endif
	};

	for (i = 0; i < ARRAY_SIZE(boot_devices); i++)
		spl_boot_list[i] = boot_devices[i];
}
#endif
