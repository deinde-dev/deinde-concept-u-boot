/*
 * cmd_strings.c - just like `strings` command
 *
 * Copyright (c) 2008 Analog Devices Inc.
 *
 * Licensed under the GPL-2 or later.
 */

#include <config.h>
#include <command.h>
#include <mapmem.h>
#include <vsprintf.h>
#include <linux/string.h>

static char *start_addr, *last_addr;

int do_strings(struct cmd_tbl *cmdtp, int flag, int argc, char *const argv[])
{
	if (argc == 1)
		return CMD_RET_USAGE;

	if ((flag & CMD_FLAG_REPEAT) == 0) {
		ulong start = hextoul(argv[1], NULL);

		if (argc > 2) {
			ulong count = hextoul(argv[2], NULL);

			start_addr = map_sysmem(start, count);
			last_addr = start_addr + count;
		} else {
			start_addr = map_sysmem(start, 0);
			last_addr = (char *)-1;
		}
	}

	char *addr = start_addr;
	do {
		puts(addr);
		puts("\n");
		addr += strlen(addr) + 1;
	} while (addr[0] && addr < last_addr);

	last_addr = addr + (last_addr - start_addr);
	start_addr = addr;

	return 0;
}

U_BOOT_CMD(
	strings, 3, 1, do_strings,
	"display strings",
	"<addr> [byte count]\n"
	"    - display strings at <addr> for at least [byte count] or first double NUL"
);
