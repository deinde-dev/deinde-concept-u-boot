// SPDX-License-Identifier: GPL-2.0+
/*
 * Aurora Innovation, Inc. Copyright 2022.
 *
 */

#include <blk.h>
#include <command.h>
#include <env.h>
#include <fs_legacy.h>
#include <getopt.h>
#include <lmb.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

int do_addr_find(struct getopt_state *gs)
{
	int argc = gs->argc;
	char *const *argv = gs->argv;
	const char *filename;
	phys_addr_t start;
	loff_t size;
	int ret;

	if (argc < 2)
		return CMD_RET_USAGE;

	if (fs_set_blk_dev(argv[1], argc >= 3 ? argv[2] : NULL, FS_TYPE_ANY)) {
		log_err("Can't set block device\n");
		return CMD_RET_FAILURE;
	}

	if (argc >= 4) {
		filename = argv[3];
	} else {
		filename = env_get("bootfile");
		if (!filename) {
			log_err("No boot file defined\n");
			return CMD_RET_FAILURE;
		}
	}

	ret = fs_size(filename, &size);
	if (ret != 0) {
		log_err("Failed to get file size\n");
		return CMD_RET_FAILURE;
	}

	if (lmb_alloc_mem(LMB_MEM_ALLOC_ANY, SZ_2M, &start, size, LMB_NONE)) {
		log_err("Failed to find enough RAM for 0x%llx bytes\n", size);

		return CMD_RET_FAILURE;
	}

	env_set_hex("loadaddr", start);
	debug("Set loadaddr to %llx\n", (u64)start);

	return 0;
}

U_BOOT_CMD_NOOPTS(
	addr_find, 4, 1, do_addr_find,
	"find a load address suitable for a file",
	"<interface> [<dev[:part]>] <filename>\n"
	"- find a consecutive region of memory sufficiently large to hold\n"
	"  the file called 'filename' from 'dev' on 'interface'. If\n"
	"  successful, 'loadaddr' will be set to the located address."
);
