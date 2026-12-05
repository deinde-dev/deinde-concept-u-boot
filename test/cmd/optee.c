// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the optee command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <errno.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the lines of the usage message */
#define HELP_HEAD	"optee - OP-TEE commands"
#define HELP_HELLO	"optee hello [<value>]   Invoke the OP-TEE " \
			"'Hello World' TA"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(HELP_HEAD);
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(HELP_HELLO);
	}
	ut_assert_console_end();

	return 0;
}

/**
 * check_hello() - Run the Hello World TA and check what it returns
 *
 * @uts: Test state
 * @cmd: Command to run
 * @before: Value the command should report passing to the TA
 * Return: 0 if OK, other value on error
 */
static int check_hello(struct unit_test_state *uts, const char *cmd,
		       uint before)
{
	ut_assertok(run_command(cmd, 0));
	ut_assert_nextline("Value before: 0x%x", before);
	ut_assert_nextline("Calling TA");

	/* the TA increments the value it is given by one */
	ut_assert_nextline("Value after: 0x%x", before + 1);
	ut_assert_console_end();

	return 0;
}

/* Test invoking the Hello World TA */
static int cmd_test_optee_base(struct unit_test_state *uts)
{
	/* the TA is emulated on sandbox, so nothing else should run this */
	if (!IS_ENABLED(CONFIG_OPTEE_TA_HELLO_WORLD))
		return -EAGAIN;

	/* with no value given the command passes zero */
	ut_assertok(check_hello(uts, "optee hello", 0));

	return 0;
}
CMD_TEST(cmd_test_optee_base, UTF_CONSOLE);

/* Test the value the command passes to the TA */
static int cmd_test_optee_value(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_OPTEE_TA_HELLO_WORLD))
		return -EAGAIN;

	ut_assertok(check_hello(uts, "optee hello 5", 5));

	/* the value is read as hex, so this is 31, not 15 */
	ut_assertok(check_hello(uts, "optee hello 1f", 0x1f));

	/* a value which is not a number at all comes out as zero */
	ut_assertok(check_hello(uts, "optee hello zz", 0));

	return 0;
}
CMD_TEST(cmd_test_optee_value, UTF_CONSOLE);

/* Test the command lines the command refuses */
static int cmd_test_optee_usage(struct unit_test_state *uts)
{
	/* the command needs a sub-command */
	ut_asserteq(1, run_command("optee", 0));
	ut_assertok(check_usage(uts));

	/* an unknown sub-command shows the usage message too */
	ut_asserteq(1, run_command("optee bad", 0));
	ut_assertok(check_usage(uts));

	/* hello takes one argument at most */
	ut_asserteq(1, run_command("optee hello 1 2", 0));
	ut_assertok(check_usage(uts));

	/*
	 * The command has no options, so the framework refuses one given in
	 * the place of the value. Without the check hextoul() reads it as
	 * zero and the TA is invoked as if no value had been given
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("optee hello -x", 0));
		ut_assertok(check_usage(uts));
	}

	return 0;
}
CMD_TEST(cmd_test_optee_usage, UTF_CONSOLE);
