// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sleep command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <time.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Delay used by these tests, in ticks: 0.05 seconds */
#define SLEEP_TICKS	(CONFIG_SYS_HZ / 20)

/*
 * Upper bound for a command which is expected to return without waiting, in
 * ticks. This is generous, since a loaded machine can hold a test up for a
 * while, but short enough to tell a delay of 10 seconds from none at all
 */
#define NO_DELAY_TICKS	(CONFIG_SYS_HZ * 5)

/* Test 'sleep' waiting for a fractional number of seconds */
static int cmd_test_sleep_base(struct unit_test_state *uts)
{
	ulong start;

	start = get_timer(0);
	ut_assertok(run_command("sleep 0.05", 0));
	ut_assert(get_timer(start) >= SLEEP_TICKS);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sleep_base, UTF_CONSOLE);

/* Test 'sleep' with a delay which is not a number */
static int cmd_test_sleep_nonnumeric(struct unit_test_state *uts)
{
	ulong start;

	/*
	 * The delay is read with dectoul(), which stops at the first character
	 * which is not a digit, so a word counts as no delay at all and the
	 * command returns at once
	 */
	start = get_timer(0);
	ut_assertok(run_command("sleep abc", 0));
	ut_assert(get_timer(start) < NO_DELAY_TICKS);

	/* the same goes for a fractional part which is not a number */
	start = get_timer(0);
	ut_assertok(run_command("sleep 0.0x", 0));
	ut_assert(get_timer(start) < NO_DELAY_TICKS);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sleep_nonnumeric, UTF_CONSOLE);

/* Test 'sleep' with the wrong number of arguments */
static int cmd_test_sleep_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("sleep", 0));
	ut_assert_nextline("sleep - delay execution for some time");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("sleep N");
	ut_assert_nextline("    - delay execution for N seconds (N is _decimal_ and can be");
	ut_assert_nextline("      fractional)");
	ut_assert_console_end();

	/* only one delay can be given */
	ut_asserteq(1, run_command("sleep 1 2", 0));
	ut_assert_nextline("sleep - delay execution for some time");
	ut_assert_skip_to_line("      fractional)");
	ut_assert_console_end();

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than being read as a delay of zero
	 */
	ut_asserteq(1, run_command("sleep -1", 0));
	ut_assert_nextline("sleep - delay execution for some time");
	ut_assert_skip_to_line("      fractional)");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sleep_usage, UTF_CONSOLE);

/* Test that Ctrl-C ends the delay early */
static int cmd_test_sleep_ctrlc(struct unit_test_state *uts)
{
	ulong start;
	int prev;

	/*
	 * Queue up a Ctrl-C before starting the command, since it only looks
	 * for one while it is waiting. Sandbox turns off Ctrl-C checking, so
	 * enable it for the duration of the command.
	 */
	console_in_puts("\x03");
	prev = disable_ctrlc(0);
	start = get_timer(0);
	ut_asserteq(1, run_command("sleep 10", 0));
	disable_ctrlc(prev);
	clear_ctrlc();

	/* the command gives up on the first check, so the delay never happens */
	ut_assert(get_timer(start) < NO_DELAY_TICKS);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sleep_ctrlc, UTF_CONSOLE);
