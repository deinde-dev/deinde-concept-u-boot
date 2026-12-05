// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the diag command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

/* The two lines the listing ends with */
#define DIAG_INFO_HINT	"Use 'diag [<test1> [<test2> ...]]' to get more info."
#define DIAG_RUN_HINT	"Use 'diag run [<test1> [<test2> ...]]' to run tests."

/* Test listing the available tests */
static int cmd_test_diag_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("diag", 0));
	ut_assert_nextline("Available hardware tests:");

	/*
	 * Sandbox selects no POST test, so nothing is listed. Skip whatever a
	 * board which does select one would show.
	 */
	ut_assert_skip_to_line(DIAG_INFO_HINT);
	ut_assert_nextline(DIAG_RUN_HINT);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_diag_base, UTF_CONSOLE);

/* Test asking for the description of a test which does not exist */
static int cmd_test_diag_info(struct unit_test_state *uts)
{
	ut_assertok(run_command("diag no-such-test", 0));
	ut_assert_nextline("no-such-test - no such test");
	ut_assert_console_end();

	/* each name is reported in turn */
	ut_assertok(run_command("diag first-test second-test", 0));
	ut_assert_nextline("first-test - no such test");
	ut_assert_nextline("second-test - no such test");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_diag_info, UTF_CONSOLE);

/* Test that an option is refused */
static int cmd_test_diag_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("diag -x", 0));
	ut_assert_nextline("diag - perform board diagnostics");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("diag     - print list of available tests");
	ut_assert_skip_to_line("         - run specified tests");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_diag_opt, UTF_CONSOLE);

/* Test running tests */
static int cmd_test_diag_run(struct unit_test_state *uts)
{
	/* with no test selected there is nothing to run and nothing to say */
	ut_assertok(run_command("diag run", 0));
	ut_assert_console_end();

	ut_assertok(run_command("diag run no-such-test", 0));
	ut_assert_nextline("no-such-test - unable to execute the test");
	ut_assert_console_end();

	ut_assertok(run_command("diag run first-test second-test", 0));
	ut_assert_nextline("first-test - unable to execute the test");
	ut_assert_nextline("second-test - unable to execute the test");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_diag_run, UTF_CONSOLE);
