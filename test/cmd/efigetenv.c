// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efigetenv command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <console.h>
#include <efi_loader.h>
#include <efi_variable.h>
#include <env.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* vendor GUID for the variables these tests create, and its string form */
#define TEST_GUID_STR	"2a9a3d7a-58f9-4d93-b4b0-5f0d1b4b1e5a"

static const efi_guid_t test_guid =
	EFI_GUID(0x2a9a3d7a, 0x58f9, 0x4d93, 0xb4, 0xb0, 0x5f, 0x0d, 0x1b,
		 0x4b, 0x1e, 0x5a);

/* the environment variable each test writes into */
#define ENVVAR		"efigetenv_value"

/* a volatile variable, so that nothing tries to write the storage */
#define ATTRS		(EFI_VARIABLE_BOOTSERVICE_ACCESS | \
			 EFI_VARIABLE_RUNTIME_ACCESS)

/**
 * setup() - bring the EFI subsystem up before the command needs it
 *
 * The command starts the subsystem itself, which emits messages on the first
 * call and queries the terminal size. Neither is what these tests are about,
 * so get both out of the way first.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int setup(struct unit_test_state *uts)
{
	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	ut_asserteq(EFI_SUCCESS, efi_init_obj_list());
	console_record_reset();

	return 0;
}

/* Test reading a variable as hexadecimal, which is the default */
static int cmd_test_efigetenv_base(struct unit_test_state *uts)
{
	static const u8 data[] = { 0x00, 0x12, 0xff };

	ut_assertok(setup(uts));
	ut_asserteq(EFI_SUCCESS,
		    efi_set_variable_int(u"TestData", &test_guid, ATTRS,
					 sizeof(data), data, false));

	ut_assertok(run_commandf("efigetenv TestData %s %s", TEST_GUID_STR,
				 ENVVAR));
	ut_assert_console_end();
	ut_asserteq_str("0012ff", env_get(ENVVAR));

	ut_assertok(env_set(ENVVAR, NULL));

	return 0;
}
CMD_TEST(cmd_test_efigetenv_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that -s reads a UTF-16 value as a string */
static int cmd_test_efigetenv_string(struct unit_test_state *uts)
{
	ut_assertok(setup(uts));
	ut_asserteq(EFI_SUCCESS,
		    efi_set_variable_int(u"TestName", &test_guid, ATTRS,
					 sizeof(u"Test") - sizeof(u16),
					 u"Test", false));

	ut_assertok(run_commandf("efigetenv -s TestName %s %s", TEST_GUID_STR,
				 ENVVAR));
	ut_assert_console_end();
	ut_asserteq_str("Test", env_get(ENVVAR));

	/* without the option the same value arrives as little-endian UTF-16 */
	ut_assertok(run_commandf("efigetenv TestName %s %s", TEST_GUID_STR,
				 ENVVAR));
	ut_asserteq_str("5400650073007400", env_get(ENVVAR));

	ut_assertok(env_set(ENVVAR, NULL));

	return 0;
}
CMD_TEST(cmd_test_efigetenv_string, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test reading a variable which does not exist */
static int cmd_test_efigetenv_missing(struct unit_test_state *uts)
{
	ut_assertok(setup(uts));

	ut_asserteq(1, run_commandf("efigetenv NoSuch %s %s", TEST_GUID_STR,
				    ENVVAR));
	ut_assert_nextline("Error: \"NoSuch\" not defined");
	ut_assert_console_end();
	ut_assertnull(env_get(ENVVAR));

	return 0;
}
CMD_TEST(cmd_test_efigetenv_missing, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/**
 * check_usage() - Check the usage message and that nothing else is printed
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(
		"efigetenv - set environment variable to content of EFI variable");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("efigetenv [-s] name guid envvar");
		ut_assert_nextline(
			"    - set environment variable 'envvar' to the EFI variable 'name'-'guid'");
		ut_assert_nextline(
			"      \"-s\": Interpret the EFI variable value as a UTF-16 string");
	}
	ut_assert_console_end();

	return 0;
}

/* Test the command lines which show the usage message */
static int cmd_test_efigetenv_usage(struct unit_test_state *uts)
{
	ut_assertok(setup(uts));

	/* too few arguments */
	ut_asserteq(1, run_command("efigetenv", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("efigetenv TestData %s", TEST_GUID_STR));
	ut_assertok(check_usage(uts));

	/* -s is the only option */
	ut_asserteq(1, run_commandf("efigetenv -x TestData %s %s",
				    TEST_GUID_STR, ENVVAR));
	ut_assertok(check_usage(uts));

	/* the GUID must be a GUID */
	ut_asserteq(1, run_commandf("efigetenv TestData not-a-guid %s",
				    ENVVAR));
	ut_assertok(check_usage(uts));

	/* a stray argument, which CONFIG_CMD_ARG_CHECK refuses */
	ut_asserteq(1, run_commandf("efigetenv TestData %s %s extra",
				    TEST_GUID_STR, ENVVAR));
	ut_assertok(check_usage(uts));

	/* one word too many, which the command framework refuses */
	ut_asserteq(1, run_commandf("efigetenv -s TestData %s %s extra",
				    TEST_GUID_STR, ENVVAR));
	ut_assertok(check_usage(uts));

	ut_assertnull(env_get(ENVVAR));

	return 0;
}
CMD_TEST(cmd_test_efigetenv_usage, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that -- ends the options, so that a name can start with a dash */
static int cmd_test_efigetenv_optend(struct unit_test_state *uts)
{
	static const u8 data[] = { 0x7f };

	ut_assertok(setup(uts));
	ut_asserteq(EFI_SUCCESS,
		    efi_set_variable_int(u"-Odd", &test_guid, ATTRS,
					 sizeof(data), data, false));

	/* without the marker the name looks like an option */
	ut_asserteq(1, run_commandf("efigetenv -Odd %s %s", TEST_GUID_STR,
				    ENVVAR));
	ut_assertok(check_usage(uts));

	ut_assertok(run_commandf("efigetenv -- -Odd %s %s", TEST_GUID_STR,
				 ENVVAR));
	ut_assert_console_end();
	ut_asserteq_str("7f", env_get(ENVVAR));

	ut_assertok(env_set(ENVVAR, NULL));

	return 0;
}
CMD_TEST(cmd_test_efigetenv_optend, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);
