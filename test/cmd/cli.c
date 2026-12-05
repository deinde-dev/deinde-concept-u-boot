// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the cli command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <cli_hush.h>
#include <command.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* Second line of the long help, which is too long for a line of C */
#define SET_HELP \
	"cli set - set the current cli, possible values are: old, modern"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("cli - cli");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("cli get - print current cli");
		ut_assert_nextline(SET_HELP);

		/* the help text ends with a newline of its own */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Check the parser the command reports at boot */
static int cmd_test_cli_base(struct unit_test_state *uts)
{
	/* the old parser is the one in use where both are built */
	ut_assertok(run_command("cli get", 0));
	ut_assert_nextline("old");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_cli_base, UTF_CONSOLE);

/* Check that the command reports the modern parser once it is in use */
static int cmd_test_cli_modern(struct unit_test_state *uts)
{
	int ret;

	gd->flags &= ~GD_FLG_HUSH_OLD_PARSER;
	gd->flags |= GD_FLG_HUSH_MODERN_PARSER;
	u_boot_hush_start_modern();

	ret = run_command("cli get", 0);
	if (!ret) {
		ut_assert_nextline("modern");
		ut_assert_console_end();
	}

	gd->flags &= ~GD_FLG_HUSH_MODERN_PARSER;
	gd->flags |= GD_FLG_HUSH_OLD_PARSER;
	u_boot_hush_start();

	return ret;
}
CMD_TEST(cmd_test_cli_modern, UTF_CONSOLE);

/* Check the usage message, which is all the command has to say for itself */
static int cmd_test_cli_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("cli", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("cli bogus", 0));
	ut_assertok(check_usage(uts));

	/* an argument the sub-command has no use for */
	ut_asserteq(1, run_command("cli get extra", 0));
	ut_assertok(check_usage(uts));

	/* the command has no options */
	ut_asserteq(1, run_command("cli -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_cli_usage, UTF_CONSOLE);

/* Check a parser name the command does not know */
static int cmd_test_cli_bad(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("cli set foo", 0));
	ut_assert_nextline("Bad value for parser name: foo");
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("cli set", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_cli_bad, UTF_CONSOLE);
