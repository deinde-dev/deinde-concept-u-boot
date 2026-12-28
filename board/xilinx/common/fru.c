// SPDX-License-Identifier: GPL-2.0
/*
 * (C) Copyright 2019 - 2020 Xilinx, Inc.
 */

#include <command.h>
#include <fdtdec.h>
#include <getopt.h>
#include <malloc.h>

#include "fru.h"

/*
 * Each sub-command is reached through cmd_invoke(), which leaves its own name
 * in argv[0], so the arguments start at argv[1] and the counts below are one
 * lower than the maxargs in the table.
 */
static int do_fru_capture(struct getopt_state *gs)
{
	char *const *argv = gs->argv;
	unsigned long addr;
	char *endp;
	u32 size;

	if (gs->argc < 3)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], &endp);
	if (*argv[1] == 0 || *endp != 0)
		return -1;

	size = hextoul(argv[2], &endp);
	if (*argv[2] == 0 || *endp != 0)
		return -1;

	return fru_capture(addr, size);
}

static int do_fru_display(struct getopt_state *gs)
{
	return fru_display(1);
}

static int do_fru_generate(struct getopt_state *gs)
{
	char *const *argv = gs->argv;
	unsigned long addr;

	if (gs->argc < 7)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], NULL);

	return fru_generate(addr, argv[2], argv[3], argv[4], argv[5], argv[6]);
}

static struct cmd_tbl cmd_fru_sub[] = {
	U_BOOT_CMD_MKENT_NOOPTS(capture, 4, 0, do_fru_capture, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(display, 2, 0, do_fru_display, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(board_gen, 8, 0, do_fru_generate, "", ""),
};

static int do_fru(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	struct cmd_tbl *c;
	int ret;

	if (argc < 2)
		return CMD_RET_USAGE;

	c = find_cmd_tbl(argv[1], &cmd_fru_sub[0],
			 ARRAY_SIZE(cmd_fru_sub));
	if (!c)
		return CMD_RET_USAGE;

	ret = cmd_invoke(c, gs->cmd_flag, argc - 1, argv + 1);

	return cmd_process_error(c, ret);
}

/***************************************************/
U_BOOT_LONGHELP(fru,
	"capture <addr> <size> - Parse and capture FRU table present at\n"
	"              <addr>. <size> is the buffer length in bytes.\n"
	"fru display - Displays content of FRU table that was captured using\n"
	"              fru capture command\n"
	"fru board_gen <addr> <manufacturer> <board name> <serial number>\n"
	"              <part number> <revision> - Generate FRU format with\n"
	"              board info area filled based on parameters. <addr> is\n"
	"              pointing to place where FRU is generated.\n");

U_BOOT_CMD_NOOPTS(
	fru, 8, 1, do_fru,
	"FRU table info",
	fru_help_text
);
