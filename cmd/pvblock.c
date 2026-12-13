// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2020 EPAM Systems Inc.
 *
 * XEN para-virtualized block device support
 */

#include <blk.h>
#include <command.h>
#include <getopt.h>

/* Current I/O Device */
static int pvblock_curr_device;

static int do_pvblock(struct getopt_state *gs)
{
	return blk_common_cmd(gs->argc, gs->argv, UCLASS_PVBLOCK,
			      &pvblock_curr_device);
}

U_BOOT_CMD_NOOPTS(
	pvblock, 5, 1, do_pvblock,
	"Para-virtualized block device",
	"info  - show available block devices\n"
	"pvblock device [dev] - show or set current device\n"
	"pvblock part [dev] - print partition table of one or all devices\n"
	"pvblock read  addr blk# cnt\n"
	"pvblock write addr blk# cnt - read/write `cnt'"
	" blocks starting at block `blk#'\n"
	"    to/from memory address `addr'"
);
