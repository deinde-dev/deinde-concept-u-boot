// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2000-2009
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

#include <command.h>
#include <getopt.h>
#include <vsprintf.h>

/*
 * The value is a number which may be negative, so getopt() must not see it:
 * 'exit -3' would come back as an unknown option '3'. The command therefore
 * reads its argument straight from the state and has no _NOOPTS entry.
 */
static int do_exit(struct getopt_state *gs)
{
	int r;

	r = 0;
	if (gs->argc > 1)
		r = simple_strtoul(gs->argv[1], NULL, 10);

	return -r - 2;
}

U_BOOT_CMD_GETOPT(
	exit,	2,	1,	do_exit,
	"exit script",
	""
);
