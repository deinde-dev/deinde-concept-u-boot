// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2025
 * Heiko Schocher, Nabladev Software Engineering, hs@nabladev.com
 *
 * based on code from cmd/md5sum.c
 */

#include <command.h>
#include <env.h>
#include <getopt.h>
#include <hash.h>

static int do_sm3sum(struct getopt_state *gs)
{
	int flags = HASH_FLAG_ENV;
	int opt;

	while (IS_ENABLED(CONFIG_SM3SUM_VERIFY) &&
	       (opt = getopt(gs, "+v")) > 0) {
		switch (opt) {
		case 'v':
			flags |= HASH_FLAG_VERIFY;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	/* Need at least: address count */
	if (gs->argc - gs->index < 2)
		return CMD_RET_USAGE;

	return hash_command("sm3_256", flags, gs->argc - gs->index,
			    &gs->argv[gs->index]);
}

#if IS_ENABLED(CONFIG_SM3SUM_VERIFY)
U_BOOT_CMD_GETOPT(sm3sum, 5, 1, do_sm3sum,
		  "compute SM3 message digest",
		  "address count [[*]sum]\n"
		  "  - compute SM3 message digest [save to sum]\n"
		  "sm3sum -v address count [*]sum\n"
		  "  - verify sm3sum of memory area"
);
#else
U_BOOT_CMD_NOOPTS(sm3sum, 4, 1, do_sm3sum,
		  "compute SM3 message digest",
		  "address count [[*]sum]\n"
		  "  - compute SM3 message digest [save to sum]"
);
#endif /* IS_ENABLED(CONFIG_SM3SUM_VERIFY) */
