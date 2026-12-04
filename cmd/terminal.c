// SPDX-License-Identifier: GPL-2.0+
/*
 * (C) Copyright 2007 OpenMoko, Inc.
 * Written by Harald Welte <laforge@openmoko.org>
 */

/*
 * Boot support
 */
#include <command.h>
#include <dm.h>
#include <getopt.h>
#include <stdio_dev.h>
#include <serial.h>

static int do_terminal(struct getopt_state *gs)
{
	int last_tilde = 0;
	struct stdio_dev *dev = NULL;

	if (gs->argc < 2)
		return CMD_RET_USAGE;

	/* Scan for selected output/input device */
	dev = stdio_get_by_name(gs->argv[1]);
	if (!dev && IS_ENABLED(CONFIG_DM_SERIAL)) {
		struct udevice *port;

		/*
		 * A driver-model serial port joins the stdio layer only when
		 * it is probed, and nothing probes a spare one
		 */
		if (!uclass_get_device_by_name(UCLASS_SERIAL, gs->argv[1],
					       &port))
			dev = stdio_get_by_name(gs->argv[1]);
	}
	if (!dev)
		return CMD_RET_USAGE;

	/*
	 * serial_reinit_all() lives in drivers/serial/serial.c, which is
	 * only built for the legacy (non-DM) serial path.  With DM serial
	 * the call is unnecessary; each device is reinit'd via its own
	 * probe.
	 */
	if (IS_ENABLED(CONFIG_SERIAL) && !IS_ENABLED(CONFIG_DM_SERIAL))
		serial_reinit_all();

	printf("Entering terminal mode for port %s\n", dev->name);
	puts("Use '~.' to leave the terminal and get back to u-boot\n");

	while (1) {
		int c;

		/* read from console and display on serial port */
		if (tstc()) {
			c = getchar();
			if (last_tilde == 1) {
				if (c == '.') {
					putc(c);
					putc('\n');
					break;
				} else {
					last_tilde = 0;
					/* write the delayed tilde */
					dev->putc(dev, '~');
					/* fall-through to print current
					 * character */
				}
			}
			if (c == '~') {
				last_tilde = 1;
				puts("[u-boot]");
				putc(c);
				/* hold the tilde back until the next character */
				continue;
			}
			dev->putc(dev, c);
		}

		/* read from serial port and display on console */
		if (dev->tstc(dev)) {
			c = dev->getc(dev);
			putc(c);
		}
	}
	return 0;
}

/***************************************************/

U_BOOT_CMD_NOOPTS(
	terminal,	3,	1,	do_terminal,
	"start terminal emulator",
	""
);
