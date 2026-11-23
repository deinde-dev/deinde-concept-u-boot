// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2018 MediaTek Inc.
 * Author: Ryder Lee <ryder.lee@mediatek.com>
 */

#include <bootm.h>
#include <clk.h>
#include <cpu_func.h>
#include <hang.h>
#include <init.h>
#include <spl.h>
#include <asm/arch/misc.h>
#include <asm/u-boot-arm.h>

__weak int mtk_soc_early_init(void)
{
	return 0;
}

void board_init_f(ulong dummy)
{
	int ret;

	if (IS_ENABLED(CONFIG_MTK_EARLY_DCACHE)) {
		/* SPL skips arch_cpu_init(), which enables the I-cache */
		icache_enable();
		mtk_early_enable_dcache();
	}

	ret = spl_early_init();
	if (ret)
		hang();

	/* enable console uart printing */
	preloader_console_init();

	/* soc early initialization */
	ret = mtk_soc_early_init();
	if (ret)
		hang();
}

void spl_board_prepare_for_boot(void)
{
	if (IS_ENABLED(CONFIG_MTK_EARLY_DCACHE))
		cleanup_before_linux();
}

u32 spl_boot_device(void)
{
	if (IS_ENABLED(CONFIG_PPL_MTK_BROM_DOWNLOAD_AGENT_FASTBOOT))
		return BOOT_DEVICE_RAM;

	if (IS_ENABLED(CONFIG_SPI))
		return BOOT_DEVICE_SPI;
	if (IS_ENABLED(CONFIG_MMC))
		return BOOT_DEVICE_MMC1;
	if (IS_ENABLED(CONFIG_NAND_SUPPORT))
		return BOOT_DEVICE_NAND;
	if (IS_ENABLED(CONFIG_NOR_SUPPORT))
		return BOOT_DEVICE_NOR;

	return BOOT_DEVICE_NONE;
}
