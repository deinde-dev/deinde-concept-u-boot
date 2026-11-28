// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for addrmap command
 *
 * Copyright (C) 2021, Bin Meng <bmeng.cn@gmail.com>
 */

#include <config.h>
#include <console.h>
#include <test/ut.h>

/* Declare a new addrmap test */
#define ADDRMAP_TEST(_name, _flags)	UNIT_TEST(_name, _flags, addrmap)

/* the heading which the command shows above the mappings */
#define HEAD_COLS	"           vaddr            paddr             size"
#define HEAD_RULE	"================ ================ ================"

/* Test 'addrmap' command output */
static int addrmap_test_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("addrmap", 0));
	ut_assert_nextline(HEAD_COLS);
	ut_assert_nextline(HEAD_RULE);

	/* sandbox maps all of its memory at a virtual address of zero */
	ut_assert_nextline("        00000000         00000000         %08lx",
			   (ulong)CFG_SYS_SDRAM_SIZE);
	ut_assert_console_end();

	return 0;
}
ADDRMAP_TEST(addrmap_test_base, UTF_CONSOLE);

/* Test that 'addrmap' shows its usage message when given an argument */
static int addrmap_test_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("addrmap extra", 0));

	/* the summary is too long to assert in full within 80 columns */
	ut_assert_nextlinen("addrmap - List non-identity virtual-physical");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	/* the command has no help text, so the line ends with a space */
	ut_assert_nextline("addrmap ");
	ut_assert_console_end();

	return 0;
}
ADDRMAP_TEST(addrmap_test_usage, UTF_CONSOLE);
