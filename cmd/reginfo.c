// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2000
 * Subodh Nijsure, SkyStream Networks, snijsure@skystream.com
 */

#include <command.h>
#include <getopt.h>
#include <asm/ppc.h>

static int do_reginfo(struct getopt_state *gs)
{
	print_reginfo();

	return 0;
}

 /**************************************************/

U_BOOT_CMD_NOOPTS(
	reginfo,	2,	1,	do_reginfo,
	"print register information",
	""
);
