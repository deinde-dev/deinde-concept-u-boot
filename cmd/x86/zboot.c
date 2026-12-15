// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2011 The Chromium OS Authors.
 * (C) Copyright 2002
 * Daniel Engström, Omicron Ceti AB, <daniel@omicron.se>
 */

#define LOG_CATEGORY	LOGC_BOOT

#include <bootm.h>
#include <command.h>
#include <getopt.h>
#include <env.h>
#include <mapmem.h>
#include <vsprintf.h>
#include <asm/zimage.h>

/* Current state of the boot */
static struct bootm_info bmi;

static int do_zboot_start(struct getopt_state *gs)
{
	ulong bzimage_addr = 0, bzimage_size, initrd_addr, initrd_size;
	int argc = gs->argc;
	char *const *argv = gs->argv;
	const char *s, *cmdline;
	ulong base_addr;
	int i;

	bootm_init(&bmi);

	log_debug("argc %d:", argc);
	for (i = 0; i < argc; i++)
		log_debug(" %s", argv[i]);
	log_debug("\n");

	/* argv[1] holds the address of the bzImage */
	s = cmd_arg1(argc, argv) ? : env_get("fileaddr");
	if (s)
		bzimage_addr = hextoul(s, NULL);
	bzimage_size = argc > 2 ? hextoul(argv[2], NULL) : 0;
	initrd_addr = argc > 3 ? hextoul(argv[3], NULL) : 0;
	initrd_size = argc > 4 ? hextoul(argv[4], NULL) : 0;
	base_addr = argc > 5 ? hextoul(argv[5], NULL) : 0;
	cmdline = argc > 6 ? env_get(argv[6]) : NULL;

	zboot_start(&bmi, bzimage_addr, bzimage_size, initrd_addr, initrd_size,
		    base_addr, cmdline);

	return 0;
}

static int do_zboot_load(struct getopt_state *gs)
{
	int ret;

	ret = zboot_load(&bmi);
	if (ret)
		return CMD_RET_FAILURE;

	return 0;
}

static int do_zboot_setup(struct getopt_state *gs)
{
	if (!bmi.base_ptr) {
		printf("base is not set: use 'zboot load' first\n");
		return CMD_RET_FAILURE;
	}

	if (zboot_setup(&bmi)) {
		puts("Setting up boot parameters failed ...\n");
		return CMD_RET_FAILURE;
	}

	return 0;
}

static int do_zboot_info(struct getopt_state *gs)
{
	zboot_info(&bmi);

	return 0;
}

static int do_zboot_go(struct getopt_state *gs)
{
	int ret;

	ret = zboot_go(&bmi);
	if (ret) {
		printf("Kernel returned! (err=%d)\n", ret);
		return CMD_RET_FAILURE;
	}

	return 0;
}

static int do_zboot_dump(struct getopt_state *gs)
{
	if (gs->argc > 1)
		bmi.base_ptr = (void *)hextoul(gs->argv[1], NULL);
	if (!bmi.base_ptr) {
		printf("No zboot setup_base\n");
		return CMD_RET_FAILURE;
	}
	zimage_dump(&bmi, true);

	return 0;
}

/* Note: This defines the complete_zboot() function */
U_BOOT_SUBCMDS(zboot,
	U_BOOT_CMD_MKENT_NOOPTS(start, 8, 1, do_zboot_start, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(load, 1, 1, do_zboot_load, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(setup, 1, 1, do_zboot_setup, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(info, 1, 1, do_zboot_info, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(go, 1, 1, do_zboot_go, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(dump, 2, 1, do_zboot_dump, "", ""),
)

static int do_zboot_states(struct getopt_state *gs, int state_mask)
{
	int ret = 0;

	log_debug("state_mask %x\n", state_mask);
	if (state_mask & ZBOOT_STATE_START)
		ret = do_zboot_start(gs);
	if (!ret && (state_mask & ZBOOT_STATE_LOAD))
		ret = do_zboot_load(gs);
	if (!ret && (state_mask & ZBOOT_STATE_SETUP))
		ret = do_zboot_setup(gs);
	if (!ret && (state_mask & ZBOOT_STATE_INFO))
		ret = do_zboot_info(gs);
	if (!ret && (state_mask & ZBOOT_STATE_GO))
		ret = do_zboot_go(gs);
	if (ret)
		return ret;

	return 0;
}

int do_zboot_parent(struct getopt_state *gs)
{
	/* determine if we have a sub command */
	if (gs->argc > 1) {
		char *endp;

		hextoul(gs->argv[1], &endp);
		/*
		 * endp pointing to nul means that argv[1] was just a valid
		 * number, so pass it along to the normal processing
		 */
		if (*endp)
			return do_zboot(gs);
	}

	do_zboot_states(gs, ZBOOT_STATE_START | ZBOOT_STATE_LOAD |
			ZBOOT_STATE_SETUP | ZBOOT_STATE_INFO | ZBOOT_STATE_GO);

	return CMD_RET_FAILURE;
}

U_BOOT_SUBCMD_DECL(
	zboot, 8, do_zboot_parent, "Boot bzImage",
	"[addr] [size] [initrd addr] [initrd size] [setup] [cmdline]\n"
	"      addr -        The optional starting address of the bzimage.\n"
	"                    If not set it defaults to the environment\n"
	"                    variable \"fileaddr\".\n"
	"      size -        The optional size of the bzimage. Defaults to\n"
	"                    zero.\n"
	"      initrd addr - The address of the initrd image to use, if any.\n"
	"      initrd size - The size of the initrd image to use, if any.\n"
	"      setup -       The address of the kernel setup region, if this\n"
	"                    is not at addr\n"
	"      cmdline -     Environment variable containing the kernel\n"
	"                    command line, to override U-Boot's normal\n"
	"                    cmdline generation\n"
	"\n"
	"Sub-commands to do part of the zboot sequence:\n"
	"\tstart [addr [arg ...]] - specify arguments\n"
	"\tload   - load OS image\n"
	"\tsetup  - set up table\n"
	"\tinfo   - show summary info\n"
	"\tgo     - start OS\n"
	"\tdump [addr]    - dump info (optional address of boot params)",
	complete_zboot
);
