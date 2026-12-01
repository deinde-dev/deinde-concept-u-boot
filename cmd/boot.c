// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2000-2003
 * Wolfgang Denk, DENX Software Engineering, wd@denx.de.
 */

/*
 * Misc boot support
 */
#include <command.h>
#include <getopt.h>
#include <net.h>
#include <vsprintf.h>

#ifdef CONFIG_CMD_GO

/* Allow ports to override the default behavior */
__attribute__((weak))
unsigned long do_go_exec(ulong (*entry)(int, char * const []), int argc,
				 char *const argv[])
{
	return entry (argc, argv);
}

static int do_go(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	ulong	addr, rc;
	int     rcode = 0;

	if (argc < 2)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], NULL);

	printf ("## Starting application at 0x%08lX ...\n", addr);
	flush();

	/*
	 * pass address parameter as argv[0] (aka command name),
	 * and all remaining args
	 */
	rc = do_go_exec ((void *)addr, argc - 1, argv + 1);
	if (rc != 0) rcode = 1;

	printf ("## Application terminated, rc = 0x%lX\n", rc);
	return rcode;
}

/* -------------------------------------------------------------------- */

U_BOOT_CMD_NOOPTS(
	go, CONFIG_SYS_MAXARGS, 1,	do_go,
	"start application at address 'addr'",
	"addr [arg ...]\n    - start application at address 'addr'\n"
	"      passing 'arg' as arguments"
);

#endif

/*
 * do_reset() keeps the classic signature: each architecture provides one,
 * code all over the tree calls it to bring the board down, and it is in the
 * jump table which standalone applications use. So the command is a wrapper
 * which hands the arguments over, leaving the level specifier to be read by
 * whichever implementation the board builds.
 */
static int do_reset_cmd(struct getopt_state *gs)
{
	/*
	 * An argument which is not a level specifier is ignored, so 'reset w'
	 * does a cold reset where the user asked for a warm one
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK) && gs->argc == 2 &&
	    *gs->argv[1] != '-')
		return CMD_RET_USAGE;

	return do_reset(NULL, gs->cmd_flag, gs->argc, gs->argv);
}

U_BOOT_CMD_GETOPT(
	reset, 2, 0,	do_reset_cmd,
	"Perform RESET of the CPU",
	"- cold boot without level specifier\n"
	"reset -h - hotreset if implemented\n"
	"reset -u - reset to firmware UI if implemented\n"
	"reset -w - warm reset if implemented"
);

#ifdef CONFIG_CMD_POWEROFF
static int do_poweroff_cmd(struct getopt_state *gs)
{
	return do_poweroff();
}

U_BOOT_CMD_NOOPTS(
	poweroff, 1, 0,	do_poweroff_cmd,
	"Perform POWEROFF of the device",
	""
);
#endif
