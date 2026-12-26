// SPDX-License-Identifier: GPL-2.0+

#include <command.h>
#include <bootcount.h>
#include <getopt.h>

static int do_bootcount_print(struct getopt_state *gs)
{
	printf("%lu\n", bootcount_load());
	return CMD_RET_SUCCESS;
}

static int do_bootcount_reset(struct getopt_state *gs)
{
	/*
	 * note that we're explicitly not resetting the environment
	 * variable, so you still have the old bootcounter available
	 */
	bootcount_store(0);
	return CMD_RET_SUCCESS;
}

static struct cmd_tbl bootcount_sub[] = {
	U_BOOT_CMD_MKENT_NOOPTS(print, 1, 1, do_bootcount_print, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(reset, 1, 1, do_bootcount_reset, "", ""),
};

static int do_bootcount(struct getopt_state *gs)
{
	return cmd_dispatch_subcmd(gs, bootcount_sub,
				   ARRAY_SIZE(bootcount_sub));
}

U_BOOT_LONGHELP(bootcount,
	"print - print current bootcounter\n"
	"reset - reset the bootcounter");

U_BOOT_CMD_NOOPTS(bootcount, 2, 1, do_bootcount,
		  "bootcount",
		  bootcount_help_text
);
