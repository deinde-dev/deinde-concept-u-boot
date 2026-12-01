// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the reset command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 *
 * The reset itself cannot be covered here: on sandbox it restarts the process
 * when a device accepts it and ends the process when none does, so either way
 * the test does not come back. What is left is the way the command reads its
 * arguments, which is all that runs before the board goes down.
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
	ut_assert_nextline("reset - Perform RESET of the CPU");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (!IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_console_end();

		return 0;
	}
	ut_assert_nextline("Usage:");
	ut_assert_nextline("reset - cold boot without level specifier");
	ut_assert_nextline("reset -h - hotreset if implemented");
	ut_assert_nextline("reset -u - reset to firmware UI if implemented");
	ut_assert_nextline("reset -w - warm reset if implemented");
	ut_assert_console_end();

	return 0;
}

/* Test that an unknown level specifier shows the usage message */
static int cmd_test_reset_opt(struct unit_test_state *uts)
{
	/* the board stays up, since the command refuses the option */
	ut_asserteq(1, run_command("reset -x", 0));
	ut_assertok(check_usage(uts));

	/* a dash on its own names no level either */
	ut_asserteq(1, run_command("reset -", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_reset_opt, UTF_CONSOLE);

/* Test that an argument which is not a level specifier is refused */
static int cmd_test_reset_arg_check(struct unit_test_state *uts)
{
	/*
	 * without the check the command resets the board, which would end the
	 * test run
	 */
	if (!IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		return -EAGAIN;

	/* a missing dash is a mistake, not a request for a cold reset */
	ut_asserteq(1, run_command("reset w", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_reset_arg_check, UTF_CONSOLE);

/* Test that more than one argument shows the usage message */
static int cmd_test_reset_args(struct unit_test_state *uts)
{
	/* the command takes one level specifier at most */
	ut_asserteq(1, run_command("reset -w extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_reset_args, UTF_CONSOLE);
