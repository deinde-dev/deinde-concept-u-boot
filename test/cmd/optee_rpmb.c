// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the optee_rpmb command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Name of the persistent value these tests write */
#define RPMB_NAME	"cmd_test_rpmb"

/* Value written to it, and its size with the terminating null byte */
#define RPMB_VALUE	"avalue"
#define RPMB_SIZE	7

/* Environment variable used by the test which reads into one */
#define RPMB_VAR	"cmd_test_rpmb_var"

/* Test writing a persistent value and reading it back */
static int cmd_test_optee_rpmb_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("optee_rpmb write_pvalue " RPMB_NAME " "
				RPMB_VALUE, 0));
	ut_assert_nextline("Wrote %d bytes", RPMB_SIZE);
	ut_assert_console_end();

	ut_assertok(run_command("optee_rpmb read_pvalue " RPMB_NAME, 0));
	ut_assert_nextline("Read %d bytes, value = %s", RPMB_SIZE, RPMB_VALUE);
	ut_assert_console_end();

	/* a second write replaces the value rather than adding to it */
	ut_assertok(run_command("optee_rpmb write_pvalue " RPMB_NAME " other",
				0));
	ut_assert_nextline("Wrote 6 bytes");
	ut_assert_console_end();

	ut_assertok(run_command("optee_rpmb read_pvalue " RPMB_NAME, 0));
	ut_assert_nextline("Read 6 bytes, value = other");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_optee_rpmb_base, UTF_CONSOLE);

/* Test reading a value into an environment variable */
static int cmd_test_optee_rpmb_env(struct unit_test_state *uts)
{
	const char *old;
	char *prev = NULL;

	old = env_get(RPMB_VAR);
	if (old)
		prev = strdup(old);

	ut_assertok(run_command("optee_rpmb write_pvalue " RPMB_NAME " "
				RPMB_VALUE, 0));
	ut_assert_nextline("Wrote %d bytes", RPMB_SIZE);
	ut_assert_console_end();

	/* with a variable to set, the value itself is not shown */
	ut_assertok(run_command("optee_rpmb read_pvalue " RPMB_NAME " "
				RPMB_VAR, 0));
	ut_assert_console_end();
	ut_asserteq_str(RPMB_VALUE, env_get(RPMB_VAR));

	ut_assertok(env_set(RPMB_VAR, prev));
	free(prev);

	return 0;
}
CMD_TEST(cmd_test_optee_rpmb_env, UTF_CONSOLE);

/*
 * Test the size hint, which only says how large a buffer to start with. A
 * hint too small for the value costs a second request and changes nothing
 * about what is read
 */
static int cmd_test_optee_rpmb_hint(struct unit_test_state *uts)
{
	ut_assertok(run_command("optee_rpmb write_pvalue " RPMB_NAME " "
				RPMB_VALUE, 0));
	ut_assert_nextline("Wrote %d bytes", RPMB_SIZE);
	ut_assert_console_end();

	ut_assertok(run_commandf("optee_rpmb read_pvalue %s %d", RPMB_NAME,
				 RPMB_SIZE - 1));
	ut_assert_nextline("Read %d bytes, value = %s", RPMB_SIZE, RPMB_VALUE);
	ut_assert_console_end();

	/* a hint larger than the value reads the same number of bytes */
	ut_assertok(run_commandf("optee_rpmb read_pvalue %s 200", RPMB_NAME));
	ut_assert_nextline("Read %d bytes, value = %s", RPMB_SIZE, RPMB_VALUE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_optee_rpmb_hint, UTF_CONSOLE);

/* Test reading a value which has never been written */
static int cmd_test_optee_rpmb_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("optee_rpmb read_pvalue cmd_test_nosuch",
				   0));
	ut_assert_nextline("Failed to read persistent value");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_optee_rpmb_missing, UTF_CONSOLE);

/* The first line of the usage message */
#define RPMB_FIRST \
	"optee_rpmb - Provides commands for accessing secure storage on RPMB on OPTEE"

/* The last line of the usage message, which ends with a blank line */
#define RPMB_LAST \
	"optee_rpmb write_pvalue <name> <value> - write a persistent value <name>"

/**
 * check_usage() - Check that the command shows its usage message
 *
 * @uts: Test state
 * Return: 0 if OK, -ve on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_skip_to_line(RPMB_LAST);
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/* Test the arguments the command refuses */
static int cmd_test_optee_rpmb_usage(struct unit_test_state *uts)
{
	/* a sub-command is required */
	ut_asserteq(1, run_command("optee_rpmb", 0));
	ut_assert_nextline(RPMB_FIRST);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assertok(check_usage(uts));

	/* and it has to be one of the two */
	ut_asserteq(1, run_command("optee_rpmb fish", 0));
	ut_assertok(check_usage(uts));

	/* read_pvalue needs a name */
	ut_asserteq(1, run_command("optee_rpmb read_pvalue", 0));
	ut_assertok(check_usage(uts));

	/* and takes at most one more argument */
	ut_asserteq(1, run_command("optee_rpmb read_pvalue " RPMB_NAME
				   " " RPMB_VAR " extra", 0));
	ut_assertok(check_usage(uts));

	/* write_pvalue needs both a name and a value */
	ut_asserteq(1, run_command("optee_rpmb write_pvalue " RPMB_NAME, 0));
	ut_assertok(check_usage(uts));

	/*
	 * Neither sub-command takes an option, so one in the place of the
	 * name is refused before the handler runs, rather than being taken
	 * for the name of a value
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("optee_rpmb read_pvalue -x", 0));
		ut_assertok(check_usage(uts));

		ut_asserteq(1, run_command("optee_rpmb write_pvalue -x y", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_optee_rpmb_usage, UTF_CONSOLE);
