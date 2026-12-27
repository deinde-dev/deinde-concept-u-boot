// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2015 Google, Inc
 */

#define LOG_CATEGORY	LOGC_EFI

#include <efi.h>
#include <event.h>
#include <init.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

static int efi_app_set_ram_top(void)
{
	gd->ram_top = (ulong)efi_get_ram_base() + gd->ram_size;

	return 0;
}
EVENT_SPY_SIMPLE(EVT_RAM_TOP, efi_app_set_ram_top);

int dram_init(void)
{
	/* gd->ram_size is set as part of EFI init */

	return 0;
}

static int efi_app_set_dram_banks(void)
{
	gd->dram[0].start = efi_get_ram_base();
	gd->dram[0].size = CONFIG_EFI_RAM_SIZE;

	return 0;
}

int dram_init_banksize(void)
{
	return efi_app_set_dram_banks();
}
