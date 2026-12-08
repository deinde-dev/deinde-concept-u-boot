// SPDX-License-Identifier: GPL-2.0+
/**
 * ufs.c - UFS specific U-Boot commands
 *
 * Copyright (C) 2019 Texas Instruments Incorporated - https://www.ti.com
 *
 */
#include <command.h>
#include <getopt.h>
#include <ufs.h>
#include <vsprintf.h>
#include <linux/string.h>

#define INIT_ERR	"Cannot initialise UFS device %d (err=%dE)\n"

static int do_ufs(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	int dev, ret;

	if (argc >= 2) {
		if (!strcmp(argv[1], "init")) {
			if (argc == 3) {
				dev = dectoul(argv[2], NULL);
				ret = ufs_probe_dev(dev);
				if (ret)
					return cmd_fail(ret, INIT_ERR,
							dev, ret);
			} else {
				ufs_probe();
			}

			return CMD_RET_SUCCESS;
		}
	}

	return CMD_RET_USAGE;
}

U_BOOT_CMD_NOOPTS(
	ufs, 3, 1, do_ufs,
	"UFS sub-system",
	"init [dev] - init UFS subsystem"
);
