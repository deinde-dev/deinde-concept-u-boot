// SPDX-License-Identifier: GPL-2.0+
/*
 * Copyright 2008 Freescale Semiconductor, Inc.
 */

#include <config.h>
#include <command.h>
#include <getopt.h>
#include <irq_func.h>
#include <linux/string.h>

static int do_interrupts(struct getopt_state *gs)
{
	if (gs->argc != 2)
		return CMD_RET_USAGE;

	if (!strcmp(gs->argv[1], "on"))
		enable_interrupts();
	else if (!strcmp(gs->argv[1], "off"))
		disable_interrupts();
	else
		return CMD_RET_USAGE;

	return 0;
}

U_BOOT_CMD_NOOPTS(
	interrupts, 2, 0, do_interrupts,
	"enable or disable interrupts",
	"[on, off]"
);

U_BOOT_CMD_NOOPTS(
	irqinfo,    1,    1,     do_irqinfo,
	"print information about IRQs",
	""
);
