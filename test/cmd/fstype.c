// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fstype command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* variable which the tests ask the command to set */
#define VARNAME		"cmd_test_fstype_var"

/**
 * save_var() - keep the value of a variable the test is about to change
 *
 * @uts: Test state
 * @name: Name of the variable
 * @copyp: Returns a copy of the value, which restore_var() frees, or NULL
 *	where the variable is unset
 * Return: 0 if OK, 1 on failure
 */
static int save_var(struct unit_test_state *uts, const char *name,
		    char **copyp)
{
	const char *val = env_get(name);

	*copyp = NULL;
	if (val) {
		*copyp = strdup(val);
		ut_assertnonnull(*copyp);
	}

	return 0;
}

/**
 * restore_var() - put a variable back as save_var() found it
 *
 * @uts: Test state
 * @name: Name of the variable
 * @copyp: Copy taken by save_var(), freed here
 * Return: 0 if OK, 1 on failure
 */
static int restore_var(struct unit_test_state *uts, const char *name,
		       char **copyp)
{
	ut_assertok(env_set(name, *copyp));
	free(*copyp);
	*copyp = NULL;

	return 0;
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("fstype - Look up a filesystem type");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fstype <interface> <dev>:<part>");
	ut_assert_nextline("- print filesystem type");
	ut_assert_nextline("fstype <interface> <dev>:<part> <varname>");
	ut_assert_nextline("- set environment variable to filesystem type");
	ut_assert_console_end();

	return 0;
}

/* Test that fstype names the filesystem on a partition */
static int cmd_test_fstype_base(struct unit_test_state *uts)
{
	/* test.py gives mmc 1 a FAT partition followed by an ext4 one */
	if (IS_ENABLED(CONFIG_FS_FAT)) {
		ut_assertok(run_command("fstype mmc 1:1", 0));
		ut_assert_nextline("fat");
		ut_assert_console_end();
	}

	if (IS_ENABLED(CONFIG_FS_EXT4) || IS_ENABLED(CONFIG_FS_EXT4L)) {
		ut_assertok(run_command("fstype mmc 1:2", 0));
		ut_assert_nextline("ext4");
		ut_assert_console_end();
	}

	/* sandbox's own filesystem has no device, so it takes '-' instead */
	ut_assertok(run_command("fstype sandbox -", 0));
	ut_assert_nextline("sandbox");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fstype_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that fstype can put the type in an environment variable */
static int cmd_test_fstype_var(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(save_var(uts, VARNAME, &old));

	ut_assertok(run_command("fstype sandbox - " VARNAME, 0));
	ut_assert_console_end();
	ut_asserteq_str("sandbox", env_get(VARNAME));

	/* a failed lookup leaves the old value alone */
	ut_asserteq(1, run_command("fstype mmc 9 " VARNAME, 0));
	ut_assert_nextline("** Bad device specification mmc 9 **");
	ut_assert_nextline("Couldn't find partition mmc 9");
	ut_assert_console_end();
	ut_asserteq_str("sandbox", env_get(VARNAME));

	ut_assertok(restore_var(uts, VARNAME, &old));

	return 0;
}
CMD_TEST(cmd_test_fstype_var, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the errors which fstype reports */
static int cmd_test_fstype_err(struct unit_test_state *uts)
{
	/* an interface which does not exist */
	ut_asserteq(1, run_command("fstype nosuchif 0", 0));
	ut_assert_nextline("** Bad device specification nosuchif 0 **");
	ut_assert_nextline("Couldn't find partition nosuchif 0");
	ut_assert_console_end();

	/* a partition which is not there */
	ut_asserteq(1, run_command("fstype mmc 1:9", 0));
	ut_assert_nextline("** Invalid partition 9 **");
	ut_assert_nextline("Couldn't find partition mmc 1:9");
	ut_assert_console_end();

	/*
	 * the whole of that device is a partition table rather than a
	 * filesystem, so no driver recognises it and nothing is printed
	 */
	ut_asserteq(1, run_command("fstype mmc 1:0", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fstype_err, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that fstype shows its usage message */
static int cmd_test_fstype_usage(struct unit_test_state *uts)
{
	/* the interface and the device are both required */
	ut_asserteq(1, run_command("fstype", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("fstype sandbox", 0));
	ut_assertok(check_usage(uts));

	/* nothing follows the variable name */
	ut_asserteq(1, run_command("fstype sandbox - " VARNAME " extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_fstype_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
