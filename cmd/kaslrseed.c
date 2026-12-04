// SPDX-License-Identifier: GPL-2.0+
/*
 * The 'kaslrseed' command takes bytes from the hardware random number
 * generator and uses them to set the kaslr-seed value in the chosen node.
 *
 * Copyright (c) 2021, Chris Morgan <macromorgan@hotmail.com>
 */

#include <command.h>
#include <dm.h>
#include <hexdump.h>
#include <malloc.h>
#include <rng.h>
#include <fdt_support.h>

/* shown when no working FDT has been set, as it is too long to write inline */
#define NO_FDT_MSG \
	"No FDT memory address configured. Please configure\n" \
	"the FDT address via \"fdt addr <address>\" command.\n" \
	"Aborting!\n"

static int do_kaslr_seed(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	int ret;

	printf("Notice: a /chosen/kaslr-seed is automatically added to the device-tree when booted via booti/bootm/bootz therefore using this command is likely no longer needed\n");

	if (!working_fdt)
		return cmd_fail(0, NO_FDT_MSG);

	ret = fdt_kaslrseed(working_fdt, true);
	if (ret < 0)
		return cmd_fail(ret, "Cannot set the kaslr-seed (err=%d)\n",
				ret);

	return 0;
}

U_BOOT_LONGHELP(kaslrseed,
	"\n"
	"  - append random bytes to chosen kaslr-seed node\n");

U_BOOT_CMD(
	kaslrseed, 1, 0, do_kaslr_seed,
	"feed bytes from the hardware random number generator to the kaslr-seed",
	kaslrseed_help_text
);
