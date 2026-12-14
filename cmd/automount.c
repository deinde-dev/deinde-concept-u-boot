// SPDX-License-Identifier: GPL-2.0+
/*
 * automount command - mount a filesystem on a directory when first used
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <getopt.h>
#include <vfs.h>

static int do_automount(struct getopt_state *gs)
{
	const char *remove = NULL, *path, *cmd;
	bool list = false, mkdir = false;
	int opt, ret;

	while ((opt = getopt(gs, "+dlr:")) > 0) {
		switch (opt) {
		case 'd':
			mkdir = true;
			break;
		case 'l':
			list = true;
			break;
		case 'r':
			remove = gs->arg;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	if (list || (!remove && gs->index == gs->argc)) {
		vfs_automount_print();
		return CMD_RET_SUCCESS;
	}

	if (remove) {
		ret = vfs_automount_remove(remove);
		if (ret)
			return cmd_fail(ret, "Cannot remove automount '%s': %dE\n",
					remove, ret);
		return CMD_RET_SUCCESS;
	}

	path = getopt_pop(gs);
	cmd = getopt_pop(gs);
	if (!cmd || gs->index != gs->argc)
		return CMD_RET_USAGE;

	if (mkdir) {
		ret = vfs_mkdir_parents(path);
		if (ret)
			return cmd_fail(ret, "Cannot create '%s': %dE\n", path,
					ret);
	}
	ret = vfs_automount_add(path, cmd);
	if (ret)
		return cmd_fail(ret, "Cannot add automount '%s': %dE\n", path,
				ret);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_GETOPT_COMPLETE(
	automount,	4,	0,	do_automount,
	"mount a filesystem on a directory when first used",
	"[-l]\n"
	"    - List the directories and their commands\n"
	"automount [-d] <path> <command>\n"
	"    - Run 'command' to mount something on 'path' when it is first\n"
	"      used, with $automount_path set to it. -d creates the directory\n"
	"automount -r <path>\n"
	"    - Remove the command from 'path'",
	vfs_cmd_complete
);
