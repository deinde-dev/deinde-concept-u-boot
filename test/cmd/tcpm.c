// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the tcpm command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the heading of 'tcpm list', with its 32- and 20-column name fields */
#define TCPM_HEADING \
	"| ID | Name                            | Parent name         | Parent uclass @ seq"

/* the last line of the help text, which ends the usage message */
#define USAGE_LAST	"tcpm info          - dump information"

/*
 * the function name log_err() puts before its message, right-aligned in
 * CONFIG_LOGF_FUNC_PAD columns
 */
#define DO_DEV		"              do_dev"

/**
 * check_log() - Check a line which log_err() has emitted
 *
 * The function name appears only where CONFIG_LOGF_FUNC is set, so the line
 * has two forms
 *
 * @uts: Test state
 * @func: Function name, padded out to CONFIG_LOGF_FUNC_PAD columns
 * @msg: Message the function emits
 * Return: 0 if the line is there, 1 on failure
 */
static int check_log(struct unit_test_state *uts, const char *func,
		     const char *msg)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("%s() %s", func, msg);
	else
		ut_assert_nextline("%s", msg);

	return 0;
}

/**
 * check_usage() - Check that the command has shown its usage message
 *
 * @uts: Test state
 * Return: 0 if the message is there, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("tcpm - TCPM sub-system");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("tcpm list          - list TCPM devices");
	ut_assert_skip_to_line(USAGE_LAST);
	ut_assert_console_end();

	return 0;
}

/*
 * Test listing the port controllers. Sandbox has none, so the heading is all
 * there is to show
 */
static int cmd_test_tcpm_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("tcpm list", 0));
	ut_assert_nextline(TCPM_HEADING);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_tcpm_base, UTF_CONSOLE);

/* Test showing and setting the controller the command works on */
static int cmd_test_tcpm_dev(struct unit_test_state *uts)
{
	/* nothing has set a controller, so there is none to show */
	ut_asserteq(1, run_command("tcpm dev", 0));
	ut_assertok(check_log(uts, DO_DEV, "TCPM device is not set!"));
	ut_assert_nextline_empty();
	ut_assertok(check_usage(uts));

	/* and there is none to set either */
	ut_asserteq(1, run_command("tcpm dev 0", 0));
	ut_assertok(check_log(uts, DO_DEV,
			      "Can't get TCPM 0: -19 (No such device)!"));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_tcpm_dev, UTF_CONSOLE);

/* Test dumping the state of the controller the command works on */
static int cmd_test_tcpm_info(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("tcpm info", 0));
	ut_assert_nextline("First, set the TCPM device!");
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_tcpm_info, UTF_CONSOLE);

/* Test the command lines which the command refuses */
static int cmd_test_tcpm_usage(struct unit_test_state *uts)
{
	/* a sub-command is needed */
	ut_asserteq(1, run_command("tcpm", 0));
	ut_assertok(check_usage(uts));

	/* and it must be one the command knows */
	ut_asserteq(1, run_command("tcpm bogus", 0));
	ut_assertok(check_usage(uts));

	/* an option is not a sub-command */
	ut_asserteq(1, run_command("tcpm -x", 0));
	ut_assertok(check_usage(uts));

	/* dev takes at most one argument */
	ut_asserteq(1, run_command("tcpm dev 0 extra", 0));
	ut_assertok(check_usage(uts));

	/* list takes none */
	ut_asserteq(1, run_command("tcpm list extra", 0));
	ut_assertok(check_usage(uts));

	/* nor does info */
	ut_asserteq(1, run_command("tcpm info extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_tcpm_usage, UTF_CONSOLE);
