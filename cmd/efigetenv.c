// SPDX-License-Identifier: GPL-2.0+
#include <charset.h>
#include <command.h>
#include <efi_loader.h>
#include <efi_variable.h>
#include <env.h>
#include <getopt.h>
#include <hexdump.h>
#include <malloc.h>
#include <u-boot/uuid.h>

/* Set a U-Boot environment variable to the contents of a UEFI variable */
static int do_efi_get_env(struct getopt_state *gs)
{
	char *const *argv;
	u16 *var_name = NULL;
	char *strdata = NULL;
	efi_uintn_t size = 0;
	bool var_content_is_utf16_string = false;
	efi_status_t ret;
	efi_guid_t guid;
	u8 *data = NULL;
	u32 attributes;
	size_t len;
	u64 time;
	u16 *p;
	int argc;
	int opt;

	ret = efi_init_obj_list();
	if (ret != EFI_SUCCESS) {
		return cmd_fail(0,
				"Error: Cannot initialize UEFI sub-system, r = %lu\n",
				ret & ~EFI_ERROR_MASK);
	}

	while ((opt = getopt(gs, "+s")) > 0) {
		switch (opt) {
		case 's':
			var_content_is_utf16_string = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	argc = gs->argc - gs->index;
	if (argc < 3)
		return CMD_RET_USAGE;

	/* a fourth argument is ignored, so refusing it is only a nicety */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK) && argc > 3)
		return CMD_RET_USAGE;
	argv = gs->argv + gs->index;

	len = utf8_utf16_strnlen(argv[0], strlen(argv[0]));
	var_name = malloc((len + 1) * 2);
	if (!var_name)
		return cmd_fail(0, "## Out of memory\n");
	p = var_name;
	utf8_utf16_strncpy(&p, argv[0], len + 1);

	if (uuid_str_to_bin(argv[1], guid.b, UUID_STR_FORMAT_GUID)) {
		ret = CMD_RET_USAGE;
		goto out;
	}

	ret = efi_get_variable_int(var_name, &guid, &attributes, &size, data,
				   &time);
	if (ret == EFI_BUFFER_TOO_SMALL) {
		data = malloc(size);
		if (!data) {
			ret = cmd_fail(0, "## Out of memory\n");
			goto out;
		}
		ret = efi_get_variable_int(var_name, &guid, &attributes,
					   &size, data, &time);
	}

	if (ret == EFI_NOT_FOUND) {
		ret = cmd_fail(0, "Error: \"%ls\" not defined\n", var_name);
		goto out;
	}

	if (ret != EFI_SUCCESS) {
		ret = cmd_fail(0, "Error: Cannot read variable, r = %lu\n",
			       ret & ~EFI_ERROR_MASK);
		goto out;
	}

	if (var_content_is_utf16_string) {
		char *p;

		len = utf16_utf8_strnlen((u16 *)data, size / 2);
		strdata = malloc(len + 1);
		if (!strdata) {
			ret = cmd_fail(0, "## Out of memory\n");
			goto out;
		}
		p = strdata;
		utf16_utf8_strncpy(&p, (u16 *)data, size / 2);
	} else {
		len = size * 2;
		strdata = malloc(len + 1);
		if (!strdata) {
			ret = cmd_fail(0, "## Out of memory\n");
			goto out;
		}
		bin2hex(strdata, data, size);
	}

	strdata[len] = '\0';

	ret = env_set(argv[2], strdata);
	if (ret) {
		ret = CMD_RET_FAILURE;
		goto out;
	}

	ret = CMD_RET_SUCCESS;
out:
	free(strdata);
	free(data);
	free(var_name);

	return ret;
}

U_BOOT_CMD_GETOPT(
	efigetenv, 5, 0, do_efi_get_env,
	"set environment variable to content of EFI variable",
	"[-s] name guid envvar\n"
	"    - set environment variable 'envvar' to the EFI variable 'name'-'guid'\n"
	"      \"-s\": Interpret the EFI variable value as a UTF-16 string"
);
