// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for backtrace command
 *
 * Copyright 2025 Canonical Ltd
 * Written by Simon Glass <simon.glass@canonical.com>
 */

#include <test/cmd.h>
#include <test/ut.h>

/* Test 'backtrace' command */
static int cmd_test_backtrace_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("backtrace", 0));

	ut_assert_nextlinen("backtrace:");
	ut_assert_nextlinen("  backtrace_show() at lib/backtrace.c:");
	ut_assert_nextlinen("  do_backtrace() at cmd/backtrace.c:");

	/*
	 * the frames between the handler and cmd_process() depend on how the
	 * command is called, so skip to the one which is always there
	 */
	ut_assert_skip_to_linen("  cmd_process() at common/command.c:");

	/* the test function appears further down the stack */
	ut_assert_skip_to_linen("  %s() at test/cmd/", __func__);

	/* the frames below the test are of no interest here */
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_backtrace_base, UTF_CONSOLE);

/* Test that 'backtrace' shows its usage message */
static int cmd_test_backtrace_usage(struct unit_test_state *uts)
{
	/* the command takes no arguments */
	ut_asserteq(1, run_command("backtrace extra", 0));
	ut_assert_nextline("backtrace - Print backtrace");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	/* the help text starts on its own line, so this one ends with a space */
	ut_assert_nextline("backtrace ");
	ut_assert_nextline(
		"    - Print a backtrace of the current call stack");
	ut_assert_console_end();

	/* nor does it take an option */
	ut_asserteq(1, run_command("backtrace -v", 0));
	ut_assert_nextline("backtrace - Print backtrace");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("backtrace ");
	ut_assert_nextline(
		"    - Print a backtrace of the current call stack");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_backtrace_usage, UTF_CONSOLE);
