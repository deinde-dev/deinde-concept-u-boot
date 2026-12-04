// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2023 Google LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <cli.h>
#include <getopt.h>

static int do_history(struct getopt_state *gs)
{
	cread_print_hist_list();

	return 0;
}

U_BOOT_CMD_NOOPTS(
	history,	CONFIG_SYS_MAXARGS,	1,	do_history,
	"print command history",
	""
);
