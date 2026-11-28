// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2000-2009
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

#include <command.h>
#include <getopt.h>
#include <linux/string.h>

static int do_echo(struct getopt_state *gs)
{
	bool space = false;
	bool newline = true;
	const char *arg;

	/*
	 * As with the shell's echo, an argument is an option only if it is
	 * made up of option letters, so that one such as '--' or '-x' is
	 * printed. Options stop at the first argument which is not one.
	 */
	while (gs->index < gs->argc) {
		arg = gs->argv[gs->index];
		if (*arg != '-' || !arg[1] || arg[1 + strspn(arg + 1, "n")])
			break;
		newline = false;
		gs->index++;
	}

	while ((arg = getopt_pop(gs))) {
		if (space)
			putc(' ');
		puts(arg);
		space = true;
	}

	if (newline)
		putc('\n');

	return 0;
}

U_BOOT_CMD_GETOPT(
	echo, CONFIG_SYS_MAXARGS, 1, do_echo,
	"echo args to console",
	"[-n] [args..]\n"
	"    - echo args to console; -n suppresses newline"
);
