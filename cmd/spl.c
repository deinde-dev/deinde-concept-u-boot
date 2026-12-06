// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (C) 2011
 * Corscience GmbH & Co. KG - Simon Schwarz <schwarz@corscience.de>
 */

#include <bootm.h>
#include <command.h>
#include <cmd_spl.h>
#include <env.h>
#include <getopt.h>
#include <image.h>
#include <log.h>
#include <mapmem.h>
#include <linux/libfdt.h>

static const char **subcmd_list[] = {

	[SPL_EXPORT_FDT] = (const char * []) {
#ifdef CONFIG_OF_LIBFDT
		"start",
		"loados",
	#ifdef CONFIG_SYS_BOOT_RAMDISK_HIGH
		"ramdisk",
	#endif
		"fdt",
		"cmdline",
		"bdt",
		"prep",
#endif
		NULL,
	},
	NULL
};

/* Calls bootm with the parameters given */
static int call_bootm(int argc, char *const argv[], const char *subcommand[])
{
	/* a sub-command, up to three addresses and the NULL which ends them */
	char *bootm_argv[5] = { NULL };

	int i = 0;
	int ret = 0;
	int j;

	/* create paramter array */
	switch (argc) {
	case 3:
		bootm_argv[3] = argv[2]; /* fdt addr */
		fallthrough;
	case 2:
		bootm_argv[2] = argv[1]; /* initrd addr */
		fallthrough;
	case 1:
		bootm_argv[1] = argv[0]; /* kernel addr */
	}

	/*
	 * - do the work -
	 * exec subcommands of bootm to init the images
	 * data structure
	 */
	while (subcommand[i] != NULL) {
		bootm_argv[0] = (char *)subcommand[i];
		debug("args %d: %s ", argc, bootm_argv[0]);
		for (j = 0; j < argc; j++)
			debug("%s ", bootm_argv[j + 1]);
		debug("\n");

		ret = bootm_boot_args(argc + 1, bootm_argv);
		debug("Subcommand retcode: %d\n", ret);
		i++;
	}

	if (ret) {
		printf("ERROR prep subcommand failed!\n");
		return -1;
	}

	return 0;
}

static struct cmd_tbl cmd_spl_export_sub[] = {
	U_BOOT_CMD_MKENT(fdt, 0, 1, (void *)SPL_EXPORT_FDT, "", ""),
};

static int spl_export(int argc, char *const argv[])
{
	const struct cmd_tbl *c;

	if (argc < 2) /* no subcommand */
		return CMD_RET_USAGE;

	c = find_cmd_tbl(argv[1], &cmd_spl_export_sub[0],
		ARRAY_SIZE(cmd_spl_export_sub));
	if (!c || (long)c->cmd > SPL_EXPORT_LAST) /* unrecognized subcommand */
		return CMD_RET_USAGE;

	argc -= 2;
	argv += 2;
	if (call_bootm(argc, argv, subcmd_list[(long)c->cmd]))
		return CMD_RET_FAILURE;

	switch ((long)c->cmd) {
#ifdef CONFIG_OF_LIBFDT
	case SPL_EXPORT_FDT: {
		ulong addr;

		if (!images.ft_addr) {
			printf("No devicetree to export\n");
			return CMD_RET_FAILURE;
		}
		addr = map_to_sysmem(images.ft_addr);
		printf("Argument image is now in RAM: 0x%lx\n", addr);
		env_set_hex("fdtargsaddr", addr);
		env_set_hex("fdtargslen", fdt_totalsize(images.ft_addr));
#ifdef CONFIG_CMD_SPL_WRITE_SIZE
		if (fdt_totalsize(images.ft_addr) > CONFIG_CMD_SPL_WRITE_SIZE)
			puts("WARN: FDT size > CMD_SPL_WRITE_SIZE\n");
#endif
		break;
	}
#endif
	}

	return 0;
}

static struct cmd_tbl cmd_spl_sub[] = {
	U_BOOT_CMD_MKENT(export, 0, 1, (void *)SPL_EXPORT, "", ""),
};

static int do_spl(struct getopt_state *gs)
{
	const struct cmd_tbl *c;

	if (gs->argc < 2) /* no subcommand */
		return CMD_RET_USAGE;

	c = find_cmd_tbl(gs->argv[1], &cmd_spl_sub[0],
			 ARRAY_SIZE(cmd_spl_sub));
	if (!c)
		return CMD_RET_USAGE;

	switch ((long)c->cmd) {
	case SPL_EXPORT:
		return spl_export(gs->argc - 1, gs->argv + 1);
	default:
		/* unrecognized command */
		return CMD_RET_USAGE;
	}
}

U_BOOT_CMD_NOOPTS(
	spl, 6 , 1, do_spl, "SPL configuration",
	"export fdt [kernel_addr] [initrd_addr] [fdt_addr]\n"
	"\tkernel_addr\taddress where a kernel image is stored.\n"
	"\t\t\tkernel is loaded as part of the boot process, but it is not started.\n"
	"\tinitrd_addr\taddress of initial ramdisk\n"
	"\t\t\tcan be set to \"-\" if fdt_addr without initrd_addr is used.\n"
	"\tfdt_addr\tthe address of the device tree."
	);
