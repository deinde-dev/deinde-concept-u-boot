// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2015 Google, Inc
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <efi.h>
#include <efi_api.h>
#include <efi_stub.h>
#include <errno.h>
#include <getopt.h>
#include <log.h>
#include <malloc.h>
#include <mapmem.h>
#include <u-boot/uuid.h>
#include <asm/global_data.h>

DECLARE_GLOBAL_DATA_PTR;

/**
 * not_app() - Report that a sub-command needs U-Boot to be the EFI app
 *
 * Return: CMD_RET_FAILURE, so that a handler can return this directly
 */
static int not_app(void)
{
	cmd_err("This command is only available in the app\n");

	return CMD_RET_FAILURE;
}

static int do_efi_image(struct getopt_state *gs)
{
	struct efi_loaded_image *lim;
	struct efi_priv *priv;
	u16 *path;

	if (!IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return not_app();

	priv = efi_get_priv();
	lim = priv->loaded_image;
	path = efi_dp_str(lim->file_path);
	printf("Loaded-image path: %ls\n", path);

	return 0;
}

static int do_efi_mem(struct getopt_state *gs)
{
	struct efi_mem_desc *orig;
	uint version, key = 0;
	int desc_size;
	int size, ret;

	if (IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES)) {
		ret = efi_get_mmap(&orig, &size, &key, &desc_size, &version);
		if (ret)
			return cmd_fail(ret, "Cannot read memory map (err=%d)\n",
					ret);
	} else {
		struct efi_entry_memmap *map;

		ret = efi_info_get(EFIET_MEMORY_MAP, (void **)&map, &size);
		switch (ret) {
		case -ENODATA:
		case -ENOENT:
			cmd_err("No EFI table available\n");
			goto done;
		case -EPROTONOSUPPORT:
			cmd_err("Incorrect EFI table version\n");
			goto done;
		}
		orig = map->desc;
		desc_size = map->desc_size;
		version = map->version;

		/* the entry holds the descriptors after its own header */
		size -= sizeof(*map);
	}
	printf("EFI table at %lx, memory map %p, size %x, key %x, version %x, descr. size %#x\n",
	       gd->arch.table, orig, size, key, version, desc_size);
	if (version != EFI_MEM_DESC_VERSION) {
		cmd_err("Incorrect memory map version\n");
		ret = -EPROTONOSUPPORT;
		goto done;
	}

	efi_show_memmap(orig, size, desc_size);
	if (IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		free(orig);
done:
	if (ret)
		cmd_err("Error: %d\n", ret);

	return ret ? CMD_RET_FAILURE : 0;
}

static int do_efi_tables(struct getopt_state *gs)
{
	struct efi_system_table *systab;

	if (IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES)) {
		systab = efi_get_priv()->sys_table;
		if (!systab)
			return cmd_fail(0, "Cannot read system table\n");
	} else {
		struct efi_entry_systable *table;
		int size;
		int ret;

		ret = efi_info_get(EFIET_SYS_TABLE, (void **)&table, &size);
		if (ret)  /* this should not happen */
			return CMD_RET_FAILURE;
		systab = map_sysmem(table->sys_table, 0);
	}

	efi_show_tables(systab);

	return 0;
}

static int do_efi_memsync(struct getopt_state *gs)
{
	bool verbose = false;
	int ret, opt;

	if (!IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return not_app();
	if (IS_ENABLED(CONFIG_X86))
		return CMD_RET_FAILURE;
	while ((opt = getopt(gs, "+v")) > 0) {
		switch (opt) {
		case 'v':
			verbose = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}
	if (!working_fdt)
		return cmd_fail(0, "No working FDT set\n");

	ret = efi_mem_reserved_sync(working_fdt, verbose);
	if (ret < 0)
		return CMD_RET_FAILURE;

	return 0;
}

static struct cmd_tbl efi_commands[] = {
	U_BOOT_CMD_MKENT_NOOPTS(image, 1, 1, do_efi_image, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(mem, 0, 1, do_efi_mem, "", ""),
	U_BOOT_CMD_MKENT_GETOPT(memsync, 2, 1, do_efi_memsync, "", ""),
	U_BOOT_CMD_MKENT_NOOPTS(tables, 1, 1, do_efi_tables, "", ""),
};

static int do_efi(struct getopt_state *gs)
{
	char *const *argv = gs->argv;
	int argc = gs->argc;
	struct cmd_tbl *efi_cmd;
	int ret;

	if (argc < 2)
		return CMD_RET_USAGE;
	efi_cmd = find_cmd_tbl(argv[1], efi_commands, ARRAY_SIZE(efi_commands));
	if (!efi_cmd || argc - 2 > efi_cmd->maxargs)
		return CMD_RET_USAGE;

	ret = cmd_invoke(efi_cmd, gs->cmd_flag, argc - 1, argv + 1);

	return cmd_process_error(efi_cmd, ret);
}

U_BOOT_CMD_GETOPT(
	efi,     4,      1,      do_efi,
	"EFI access",
	"image            Dump loaded-image info\n"
	"mem              Dump memory map\n"
	"memsync [-v]     Sync EFI memory map with DT reserved-memory\n"
	"tables           Dump tables"
);
