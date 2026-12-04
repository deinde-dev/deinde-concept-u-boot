// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2011
 * Joe Hershberger, National Instruments, joe.hershberger@ni.com
 *
 * (C) Copyright 2000
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

#include <command.h>
#include <getopt.h>
#include <hash.h>
#include <u-boot/sha1.h>

static int do_sha1sum(struct getopt_state *gs)
{
	int flags = HASH_FLAG_ENV;
	int opt;

	while (IS_ENABLED(CONFIG_SHA1SUM_VERIFY) &&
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

	return hash_command("sha1", flags, gs->argc - gs->index,
			    &gs->argv[gs->index]);
}

#ifdef CONFIG_SHA1SUM_VERIFY
U_BOOT_CMD_GETOPT(
	sha1sum,	5,	1,	do_sha1sum,
	"compute SHA1 message digest",
	"address count [[*]sum]\n"
		"    - compute SHA1 message digest [save to sum]\n"
	"sha1sum -v address count [*]sum\n"
		"    - verify sha1sum of memory area"
);
#else
U_BOOT_CMD_NOOPTS(
	sha1sum,	4,	1,	do_sha1sum,
	"compute SHA1 message digest",
	"address count [[*]sum]\n"
		"    - compute SHA1 message digest [save to sum]"
);
#endif
