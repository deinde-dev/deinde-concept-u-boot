// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright (c) 2020 Wind River Systems, Inc.
 *
 * Author:
 *   Bin Meng <bin.meng@windriver.com>
 *
 * A command interface to access misc devices with MISC uclass driver APIs.
 */

#include <command.h>
#include <dm.h>
#include <errno.h>
#include <getopt.h>
#include <mapmem.h>
#include <misc.h>

enum misc_op {
	MISC_OP_READ,
	MISC_OP_WRITE
};

static char *misc_op_str[] = {
	"read",
	"write"
};

static int do_misc_list(struct getopt_state *gs)
{
	struct udevice *dev;

	printf("Device               Index     Driver\n");
	printf("-------------------------------------\n");
	for (uclass_first_device(UCLASS_MISC, &dev);
	     dev;
	     uclass_next_device(&dev)) {
		printf("%-20s %5d %10s\n", dev->name, dev_seq(dev),
		       dev->driver->name);
	}

	return 0;
}

static int do_misc_op(struct getopt_state *gs, enum misc_op op)
{
	char *const *argv = gs->argv;
	struct udevice *dev;
	int offset;
	ulong addr;
	void *buf;
	int size;
	int ret;

	ret = uclass_get_device_by_name(UCLASS_MISC, argv[1], &dev);
	if (ret) {
		printf("Unable to find device %s\n", argv[1]);
		return ret;
	}

	offset = hextoul(argv[2], NULL);
	addr = hextoul(argv[3], NULL);
	size = hextoul(argv[4], NULL);
	buf = map_sysmem(addr, size);

	if (op == MISC_OP_READ)
		ret = misc_read(dev, offset, buf, size);
	else
		ret = misc_write(dev, offset, buf, size);
	unmap_sysmem(buf);

	if (ret < 0) {
		if (ret == -ENOSYS) {
			printf("The device does not support %s\n",
			       misc_op_str[op]);
			ret = 0;
		}
	} else {
		if (ret == size)
			ret = 0;
		else
			printf("Partially %s %d bytes\n", misc_op_str[op], ret);
	}

	return ret;
}

static int do_misc_read(struct getopt_state *gs)
{
	return do_misc_op(gs, MISC_OP_READ);
}

static int do_misc_write(struct getopt_state *gs)
{
	return do_misc_op(gs, MISC_OP_WRITE);
}

static struct cmd_tbl misc_commands[] = {
	U_BOOT_CMD_MKENT_NOOPTS(list, 0, 1, do_misc_list, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(read, 4, 1, do_misc_read, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(write, 4, 1, do_misc_write, "", ""),
};

static int do_misc(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	struct cmd_tbl *misc_cmd;
	int ret;

	if (argc < 2)
		return CMD_RET_USAGE;
	misc_cmd = find_cmd_tbl(argv[1], misc_commands,
				ARRAY_SIZE(misc_commands));
	if (!misc_cmd || argc - 2 != misc_cmd->maxargs)
		return CMD_RET_USAGE;

	ret = cmd_invoke(misc_cmd, gs->cmd_flag, argc - 1, argv + 1);

	return cmd_process_error(misc_cmd, ret);
}

U_BOOT_CMD_NOOPTS(
	misc,	6,	1,	do_misc,
	"Access miscellaneous devices with MISC uclass driver APIs",
	"list                       - list all miscellaneous devices\n"
	"misc read  name offset addr len - read `len' bytes starting at\n"
	"				  `offset' of device `name'\n"
	"				  to memory at `addr'\n"
	"misc write name offset addr len - write `len' bytes starting at\n"
	"				  `offset' of device `name'\n"
	"				  from memory at `addr'"
);
