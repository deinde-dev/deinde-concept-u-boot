// SPDX-License-Identifier: GPL-2.0+
/*
 * The 'exception' command can be used for testing exception handling.
 *
 * Copyright (c) 2018, Heinrich Schuchardt <xypron.glpk@gmx.de>
 */

#include <command.h>

static int do_undefined(struct getopt_state *gs)
{
	asm volatile (".word 0xffff\n");
	return CMD_RET_FAILURE;
}

static struct cmd_tbl cmd_sub[] = {
	U_BOOT_CMD_MKENT_NOOPTS(undefined, CONFIG_SYS_MAXARGS, 1, do_undefined,
				"", ""),
};

U_BOOT_LONGHELP(exception,
	"<ex>\n"
	"  The following exceptions are available:\n"
	"  undefined  - undefined instruction\n");

#include <exception.h>
