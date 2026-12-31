// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2026 MediaTek Inc.
 * Author: Chris-QJ Chen <chris-qj.chen@mediatek.com>
 */

#include <cpu_func.h>
#include <event.h>
#include <fdtdec.h>
#include <stdio.h>
#include <wdt.h>
#include <asm/global_data.h>
#include <asm/system.h>
#include <dm/uclass.h>
#include <linux/kernel.h>
#include <linux/sizes.h>

#include "../cpu.h"

DECLARE_GLOBAL_DATA_PTR;

int dram_init(void)
{
	return fdtdec_setup_mem_size_base();
}

static int mt8189_limit_ram_top(void)
{
	/*
	 * Limit gd->ram_top not exceeding SZ_4G. Because some peripherals like
	 * MMC requires DMA buffer allocated below SZ_4G.
	 */
	gd->ram_top = min(gd->ram_top, SZ_4G);

	return 0;
}
EVENT_SPY_SIMPLE(EVT_RAM_TOP, mt8189_limit_ram_top);

void reset_cpu(void)
{
	struct udevice *wdt;

	if (IS_ENABLED(CONFIG_PSCI_RESET)) {
		psci_system_reset();
	} else if (IS_ENABLED(CONFIG_WDT)) {
		uclass_first_device(UCLASS_WDT, &wdt);
		if (wdt)
			wdt_expire_now(wdt, 0);
	}
}

static const char *mediatek_get_segment_name_string(void)
{
	u32 seg = mediatek_sip_segment_name();

	switch (seg) {
	case 0x80:
		return "MT8391AV/AZA";
	case 0x81:
		return "MT8371AV/AZA";
	case 0x82:
		return "MT8371LV/AZA";
	case 0x88:
		return "MT8391IV/AZA";
	case 0x89:
		return "MT8371IV/AZA";
	default:
		return NULL;
	}
}

static int mt8189_show_cpu(void)
{
	const char *seg_name = mediatek_get_segment_name_string();
	u32 part = mediatek_sip_part_name();

	if (seg_name)
		printf("CPU:   MediaTek %s\n", seg_name);
	else if (part)
		printf("CPU:   MediaTek part MT%.4x\n", part);
	else
		printf("CPU:   MediaTek MT8189\n");

	return 0;
}
EVENT_SPY_SIMPLE_IF(CONFIG_DISPLAY_CPUINFO_SOC, EVT_SHOW_CPU_INFO,
		    mt8189_show_cpu);
