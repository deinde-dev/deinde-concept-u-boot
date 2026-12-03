// SPDX-License-Identifier: GPL-2.0+
/*
 * Control of settings for Shim
 *
 * Copyright 2025 Simon Glass <sjg@chromium.org>
 */

#include <abuf.h>
#include <command.h>
#include <efi_loader.h>
#include <efi_variable.h>
#include <errno.h>
#include <getopt.h>
#include <shim.h>
#include <vsprintf.h>

static int do_shim_debug(struct getopt_state *gs)
{
	bool non_volatile = false;
	efi_status_t eret;
	struct abuf buf;
	u32 value;
	u32 attr;
	int opt, ret;

	while ((opt = getopt(gs, "+n")) > 0) {
		switch (opt) {
		case 'n':
			non_volatile = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	/* the variable needs the EFI subsystem, which may not be up yet */
	eret = efi_init_obj_list();
	if (eret != EFI_SUCCESS)
		return cmd_fail(0, "Cannot initialise UEFI (err=%lx)\n", eret);

	if (gs->index == gs->argc) {
		/*
		 * -n says how to write the value, so on its own it is
		 * otherwise ignored
		 */
		if (IS_ENABLED(CONFIG_CMD_ARG_CHECK) && non_volatile)
			return CMD_RET_USAGE;
		ret = efi_read_var(SHIM_VERBOSE_VAR_NAME, &efi_shim_lock, &attr,
				   &buf, NULL);
		if (ret == -ENOENT) {
			value = 0;
		} else if (ret) {
			return cmd_fail(ret,
					"Failed to read variable (err=%dE)\n",
					ret);
		} else if (buf.size != sizeof(value)) {
			return cmd_fail(0, "Invalid value size %zd\n",
					buf.size);
		} else {
			value = *(typeof(value) *)buf.data;
		}
		printf("%d\n", value);
	} else {
		attr = EFI_VARIABLE_BOOTSERVICE_ACCESS;
		if (non_volatile)
			attr |= EFI_VARIABLE_NON_VOLATILE;
		value = hextoul(gs->argv[gs->index], NULL) ? 1 : 0;
		eret = efi_set_variable_int(SHIM_VERBOSE_VAR_NAME,
					    &efi_shim_lock, attr,
					    sizeof(value), &value, false);
		if (eret)
			return cmd_fail(0,
					"Failed to write variable (err=%lx)\n",
					eret);
	}

	return 0;
}

U_BOOT_LONGHELP(shim,
	"debug [[-n] <0/1>]  - Enable / disable debug verbose mode");

U_BOOT_CMD_WITH_SUBCMDS(shim, "Shim utilities", shim_help_text,
	U_BOOT_CMD_MKENT_GETOPT(debug, 3, 1, do_shim_debug, "", ""));
