// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2020 Broadcom
 */

#include <command.h>
#include <broadcom/chimp.h>

/* This command should be called after loading the nitro binaries */
static int do_chimp_hs(struct cmd_tbl *cmdtp, int flag, int argc,
		       char *const argv[])
{
	u32 hstatus;

	if (chimp_handshake_status_optee(0, &hstatus))
		return CMD_RET_FAILURE;

	if (hstatus != CHIMP_HANDSHAKE_SUCCESS) {
		printf("ERROR: ChiMP Handshake status 0x%x\n", hstatus);
		return CMD_RET_FAILURE;
	}

	printf("ChiMP Handshake successful\n");

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD
	(chimp_hs, 1, 1, do_chimp_hs,
	 "Verify the Chimp handshake",
	 "chimp_hs\n"
);
