// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the strings command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <errno.h>
#include <mapmem.h>
#include <linux/string.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/*
 * Address of the strings the tests display. A board with no default load
 * address leaves CONFIG_SYS_LOAD_ADDR at 0 and qemu-arm-sbsa has no memory
 * below 4GB, so each test checks this against the start of memory.
 */
#define STRINGS_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xf000)

/*
 * Three strings, each with its terminator, followed by the empty string
 * which stops the command. The literal provides that final NUL itself.
 */
static const char strings_data[] = "first\0second\0third\0";

/* Offset of the second string, which is where a repeat carries on from */
#define SECOND_OFFSET	6

/* The second line of the usage message, too long to write out in one line */
#define USAGE_HELP	"    - display strings at <addr> for at least " \
			"[byte count] or first double NUL"

/* Write the strings which the tests display */
static void setup_data(void)
{
	void *buf;

	buf = map_sysmem(STRINGS_ADDR, sizeof(strings_data));
	memcpy(buf, strings_data, sizeof(strings_data));
	unmap_sysmem(buf);
}

/* Test displaying strings until the double NUL which ends them */
static int cmd_test_strings_base(struct unit_test_state *uts)
{
	if (gd->ram_base > STRINGS_ADDR)
		return -EAGAIN;
	setup_data();

	ut_assertok(run_commandf("strings %lx", STRINGS_ADDR));
	ut_assert_nextline("first");
	ut_assert_nextline("second");
	ut_assert_nextline("third");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_strings_base, UTF_CONSOLE);

/* Test the byte count, which the command treats as a lower bound */
static int cmd_test_strings_count(struct unit_test_state *uts)
{
	if (gd->ram_base > STRINGS_ADDR)
		return -EAGAIN;
	setup_data();

	/* a count which stops within the first string still shows all of it */
	ut_assertok(run_commandf("strings %lx 2", STRINGS_ADDR));
	ut_assert_nextline("first");
	ut_assert_console_end();

	/* a count of zero shows one string, since the first is always shown */
	ut_assertok(run_commandf("strings %lx 0", STRINGS_ADDR));
	ut_assert_nextline("first");
	ut_assert_console_end();

	/* the count is reached exactly, so the second string is left out */
	ut_assertok(run_commandf("strings %lx %x", STRINGS_ADDR,
				 SECOND_OFFSET));
	ut_assert_nextline("first");
	ut_assert_console_end();

	/* one byte more brings the second string in */
	ut_assertok(run_commandf("strings %lx %x", STRINGS_ADDR,
				 SECOND_OFFSET + 1));
	ut_assert_nextline("first");
	ut_assert_nextline("second");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_strings_count, UTF_CONSOLE);

/* Test that a repeat carries on where the previous command stopped */
static int cmd_test_strings_repeat(struct unit_test_state *uts)
{
	char addr_str[20];
	char *const argv[] = {"strings", addr_str, "6"};
	int repeatable = 1;	/* cmd_process() only clears this */

	if (gd->ram_base > STRINGS_ADDR)
		return -EAGAIN;
	setup_data();
	snprintf(addr_str, sizeof(addr_str), "%lx", STRINGS_ADDR);

	/* the first invocation shows the first string and nothing more */
	ut_assertok(cmd_process(0, ARRAY_SIZE(argv), argv, &repeatable, NULL));
	ut_assert_nextline("first");
	ut_assert_console_end();
	ut_asserteq(1, repeatable);

	/* pressing Enter moves on to the next string */
	ut_assertok(cmd_process(CMD_FLAG_REPEAT, ARRAY_SIZE(argv), argv,
				&repeatable, NULL));
	ut_assert_nextline("second");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_strings_repeat, UTF_CONSOLE);

/* Test the usage message, which an address of its own does not show */
static int cmd_test_strings_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("strings", 0));
	ut_assert_nextline("strings - display strings");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("strings <addr> [byte count]");
	ut_assert_nextline(USAGE_HELP);
	ut_assert_console_end();

	/* an option the command does not have is refused before it runs */
	ut_asserteq(1, run_commandf("strings -x %lx", STRINGS_ADDR));
	ut_assert_nextline("strings - display strings");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_strings_usage, UTF_CONSOLE);
