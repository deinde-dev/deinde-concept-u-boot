// SPDX-License-Identifier: GPL-2.0+
/*
 * The 'cpuid' command provides access to the CPU's cpuid information
 *
 * Copyright 2024 Google, LLC
 * Written by Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <getopt.h>
#include <vsprintf.h>
#include <asm/cpu.h>

static int do_cpuid(struct getopt_state *gs)
{
	struct cpuid_result res;
	ulong op;

	if (gs->argc < 2)
		return CMD_RET_USAGE;

	op = hextoul(gs->argv[1], NULL);
	res = cpuid(op);
	printf("eax %08x\n", res.eax);
	printf("ebx %08x\n", res.ebx);
	printf("ecx %08x\n", res.ecx);
	printf("edx %08x\n", res.edx);

	return 0;
}

U_BOOT_LONGHELP(cpuid, "<op>");

U_BOOT_CMD_NOOPTS(
	cpuid,	2,	1,	do_cpuid,
	"Show CPU Identification information", cpuid_help_text
);
