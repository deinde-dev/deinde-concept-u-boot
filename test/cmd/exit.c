// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for exit command
 *
 * Copyright 2022 Marek Vasut <marex@denx.de>
 */

#include <console.h>
#include <mapmem.h>
#include <test/ut.h>

/* Declare a new exit test */
#define EXIT_TEST(_name, _flags)	UNIT_TEST(_name, _flags, exit)

/* Test 'exit' leaving a script, with and without a value */
static int cmd_test_exit_base(struct unit_test_state *uts)
{
	int i;

	/*
	 * Test 'exit' with parameter -3, -2, -1, 0, 1, 2, 3 . Use all those
	 * parameters to cover also the special return value -2 that is used
	 * in HUSH to detect exit command.
	 *
	 * Always test whether 'exit' command:
	 * - exits out of the 'run' command
	 * - return value is propagated out of the 'run' command
	 * - return value can be tested on outside of 'run' command
	 * - return value can be printed outside of 'run' command
	 */
	for (i = -3; i <= 3; i++) {
		ut_assertok(run_commandf("setenv foo 'echo bar ; exit %d ; echo baz' ; run foo ; echo $?", i));
		ut_assert_nextline("bar");
		ut_assert_nextline("%d", i > 0 ? i : 0);
		ut_assert_console_end();

		ut_assertok(run_commandf("setenv foo 'echo bar ; exit %d ; echo baz' ; run foo && echo quux ; echo $?", i));
		ut_assert_nextline("bar");
		if (i <= 0)
			ut_assert_nextline("quux");
		ut_assert_nextline("%d", i > 0 ? i : 0);
		ut_assert_console_end();

		ut_assertok(run_commandf("setenv foo 'echo bar ; exit %d ; echo baz' ; run foo || echo quux ; echo $?", i));
		ut_assert_nextline("bar");
		if (i > 0)
			ut_assert_nextline("quux");
		/* Either 'exit' returns 0, or 'echo quux' returns 0 */
		ut_assert_nextline("0");
		ut_assert_console_end();
	}

	/* Validate that 'exit' behaves the same way as 'exit 0' */
	ut_assertok(run_commandf("setenv foo 'echo bar ; exit ; echo baz' ; run foo ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("0");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; exit ; echo baz' ; run foo && echo quux ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("quux");
	ut_assert_nextline("0");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; exit ; echo baz' ; run foo || echo quux ; echo $?"));
	ut_assert_nextline("bar");
	/* Either 'exit' returns 0, or 'echo quux' returns 0 */
	ut_assert_nextline("0");
	ut_assert_console_end();

	/* Validate that return value still propagates from 'run' command */
	ut_assertok(run_commandf("setenv foo 'echo bar ; true' ; run foo ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("0");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; true' ; run foo && echo quux ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("quux");
	ut_assert_nextline("0");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; true' ; run foo || echo quux ; echo $?"));
	ut_assert_nextline("bar");
	/* The 'true' returns 0 */
	ut_assert_nextline("0");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; false' ; run foo ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("1");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; false' ; run foo && echo quux ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("1");
	ut_assert_console_end();

	ut_assertok(run_commandf("setenv foo 'echo bar ; false' ; run foo || echo quux ; echo $?"));
	ut_assert_nextline("bar");
	ut_assert_nextline("quux");
	/* The 'echo quux' returns 0 */
	ut_assert_nextline("0");
	ut_assert_console_end();

	return 0;
}
EXIT_TEST(cmd_test_exit_base, UTF_CONSOLE);

/* Test that 'exit' leaves only the innermost script */
static int cmd_test_exit_nested(struct unit_test_state *uts)
{
	ut_assertok(run_commandf(
		"setenv exit_inner 'echo entry inner ; exit ; echo inner done' ; "
		"setenv exit_outer 'echo entry outer ; run exit_inner ; echo outer done' ; "
		"run exit_outer ; echo $?"));
	ut_assert_nextline("entry outer");
	ut_assert_nextline("entry inner");
	ut_assert_nextline("outer done");
	ut_assert_nextline("0");
	ut_assert_console_end();

	/* leave nothing behind for other tests */
	ut_assertok(run_command("setenv exit_inner ; setenv exit_outer", 0));
	ut_assert_console_end();

	return 0;
}
EXIT_TEST(cmd_test_exit_nested, UTF_CONSOLE);

/* Test how 'exit' reads its value */
static int cmd_test_exit_value(struct unit_test_state *uts)
{
	/* a value of more than a byte comes through as it is */
	ut_assertok(run_commandf("setenv foo 'exit 300' ; run foo ; echo $?"));
	ut_assert_nextline("300");
	ut_assert_console_end();

	/* the value is read as an ordinary U-Boot number */
	ut_assertok(run_commandf("setenv foo 'exit 0x10' ; run foo ; echo $?"));
	ut_assert_nextline("16");
	ut_assert_console_end();

	/* anything which is not a number gives 0 */
	ut_assertok(run_commandf("setenv foo 'exit abc' ; run foo ; echo $?"));
	ut_assert_nextline("0");
	ut_assert_console_end();

	return 0;
}
EXIT_TEST(cmd_test_exit_value, UTF_CONSOLE);

/* Test that 'exit' shows its usage message when given too many arguments */
static int cmd_test_exit_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("exit 1 2", 0));
	ut_assert_nextline("exit - exit script");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");

		/* the command has no help text, so the line ends with a space */
		ut_assert_nextline("exit ");
	}
	ut_assert_console_end();

	return 0;
}
EXIT_TEST(cmd_test_exit_usage, UTF_CONSOLE);
