// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2025 BayLibre, SAS
 */

#include <command.h>
#include <dm.h>
#include <display.h>
#include <edid.h>
#include <getopt.h>

static int do_read_edid(struct getopt_state *gs)
{
	struct udevice *dev;
	int ret;
	u8 edid[EDID_EXT_SIZE];

	/* Get the first display device (UCLASS_DISPLAY) */
	ret = uclass_first_device_err(UCLASS_DISPLAY, &dev);
	if (ret)
		return cmd_fail(ret, "Cannot get display device: %d\n", ret);

	ret = display_read_edid(dev, edid, EDID_EXT_SIZE);
	if (ret < 0)
		return cmd_fail(ret, "Cannot read edid: %d\n", ret);

	edid_print_info((struct edid1_info *)edid);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS(
	read_edid, 1, 0, do_read_edid,
	"Read and print EDID from display",
	""
);
