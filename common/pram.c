// SPDX-License-Identifier: GPL-2.0+
/*
 * Protected RAM, which U-Boot reserves at the top of memory and leaves alone
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <config.h>
#include <env.h>
#include <pram.h>
#include <vsprintf.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

ulong pram_get_size(void)
{
	return env_get_ulong("pram", 10, CFG_PRAM);
}

int pram_reserve(void)
{
	ulong size = pram_get_size();

	gd->relocaddr -= size << 10;
	debug("Reserving %ldk for protected RAM at %08lx\n", size,
	      gd->relocaddr);

	return 0;
}

int pram_set_env(void)
{
	char memsz[32];

	sprintf(memsz, "%ldk", (long)(gd->ram_size / 1024 - pram_get_size()));
	env_set("mem", memsz);

	return 0;
}
