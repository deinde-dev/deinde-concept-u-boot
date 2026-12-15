// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the exception command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("exception - Forces an exception to occur");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("exception <ex>");
		ut_assert_nextline("  The following exceptions are available:");
	}

	/*
	 * Each architecture offers its own exceptions, so drop the list which
	 * follows rather than asserting on it
	 */
	console_record_reset();

	return 0;
}

/*
 * Test the arguments the command refuses. The exceptions themselves reset the
 * board, so test/py/tests/test_sandbox_exit.py covers those.
 */
static int cmd_test_exception_usage(struct unit_test_state *uts)
{
	/* the command needs an exception to raise */
	ut_asserteq(1, run_command("exception", 0));
	ut_assertok(check_usage(uts));

	/* it raises none that it does not know */
	ut_asserteq(1, run_command("exception bogus", 0));
	ut_assertok(check_usage(uts));

	/* it takes one exception, not two */
	ut_asserteq(1, run_command("exception undefined undefined", 0));
	ut_assertok(check_usage(uts));

	/* and it has no options */
	ut_asserteq(1, run_command("exception -b", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_exception_usage, UTF_CONSOLE);
