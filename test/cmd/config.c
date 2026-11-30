// SPDX-License-Identifier: GPL-2.0
/*
 * Tests for config command
 */

#include <console.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the two help lines, too long to write out where they are used */
#define HELP_OPT	"When the optional argument is given, only lines containing"
#define HELP_CASE	"that string are printed. Matching is case-insensitive."

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("config - print .config");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("config [str]");
		ut_assert_nextline_empty();
		ut_assert_nextline(HELP_OPT);
		ut_assert_nextline(HELP_CASE);
	}
	ut_assert_console_end();

	return 0;
}

/* Test printing the whole .config */
static int cmd_test_config_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("config", 0));
	ut_assert_skip_to_line("# Automatically generated file; DO NOT EDIT.");
	ut_assert_skip_to_linen("# Compiler:");
	ut_assert_skip_to_line("CONFIG_CMD_CONFIG=y");

	/* the thousands of lines which follow are of no interest here */
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_config_base, UTF_CONSOLE);

/* Test printing only the lines which contain a string */
static int cmd_test_config_search(struct unit_test_state *uts)
{
	/* matching ignores case, so a lower-case string finds the line */
	ut_assertok(run_command("config cmd_config=y", 0));
	ut_assert_nextline("CONFIG_CMD_CONFIG=y");
	ut_assert_console_end();

	/* every line containing the string is printed */
	ut_assertok(run_command("config CMD_CONFIG", 0));
	ut_assert_nextline("CONFIG_CMD_CONFIG=y");
	ut_assert_nextlinen("CONFIG_CMD_CONFIG_EXTRA_TEXT=");
	ut_assert_console_end();

	/* a string which appears nowhere prints nothing and is not an error */
	ut_assertok(run_command("config 'this string never appears in .config'",
				0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_config_search, UTF_CONSOLE);

/* Test the arguments the command refuses */
static int cmd_test_config_usage(struct unit_test_state *uts)
{
	/* it takes only the one string to search for */
	ut_asserteq(1, run_command("config a b", 0));
	ut_assertok(check_usage(uts));

	/*
	 * The command takes no options, so one is refused before it runs,
	 * rather than being looked for in the .config
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("config -x", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_config_usage, UTF_CONSOLE);
