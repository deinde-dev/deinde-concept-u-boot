// SPDX-License-Identifier: GPL-2.0
/*
 * Intel PMC command
 *
 * Copyright 2019 Google LLC
 */

#include <command.h>
#include <dm.h>
#include <getopt.h>
#include <power/acpi_pmc.h>

static int get_pmc_dev(struct udevice **devp)
{
	struct udevice *dev;
	int ret;

	ret = uclass_first_device_err(UCLASS_ACPI_PMC, &dev);
	if (ret) {
		cmd_err("Could not find device (err=%d)\n", ret);
		return ret;
	}
	ret = pmc_init(dev);
	if (ret) {
		cmd_err("Could not init device (err=%d)\n", ret);
		return ret;
	}
	*devp = dev;

	return 0;
}

static int do_pmc_init(struct getopt_state *gs)
{
	struct udevice *dev;
	int ret;

	ret = get_pmc_dev(&dev);
	if (ret)
		return CMD_RET_FAILURE;

	return 0;
}

static int do_pmc_info(struct getopt_state *gs)
{
	struct udevice *dev;
	int ret;

	ret = get_pmc_dev(&dev);
	if (ret)
		return CMD_RET_FAILURE;
	pmc_dump_info(dev);

	return 0;
}

static struct cmd_tbl cmd_pmc_sub[] = {
	U_BOOT_CMD_MKENT_NOOPTS(init, 1, 1, do_pmc_init, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(info, 1, 1, do_pmc_info, "", ""),
};

static int do_pmc(struct getopt_state *gs)
{
	return cmd_dispatch_subcmd(gs, cmd_pmc_sub, ARRAY_SIZE(cmd_pmc_sub));
}

U_BOOT_CMD_NOOPTS(
	pmc, 2, 1, do_pmc, "Power-management controller info",
	"info - read state and show info about the PMC\n"
	"pmc init - read state from the PMC\n"
	);
