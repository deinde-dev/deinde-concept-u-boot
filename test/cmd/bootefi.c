// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the bootefi command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <efi_loader.h>
#include <env.h>
#include <test/cmd.h>
#include <test/ut.h>

/* load options which the hello-world application shows */
#define LOAD_OPTIONS	"Greetings to the world"

/* an address which holds no EFI binary */
#define BAD_ADDR	"1000"

/*
 * the name of the command's function, right-aligned in CONFIG_LOGF_FUNC_PAD
 * (20) characters as the log emits it
 */
#define FUNC_BOOTEFI	"          do_bootefi"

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
 * check_usage() - Check the first lines of the usage message
 *
 * The command brings the EFI subsystem up before it checks its arguments, so
 * the log output of that comes first. The help text lists the sub-commands
 * which the board has, so only the heading is the same everywhere.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_skip_to_line("bootefi - Boots an EFI payload from memory");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP))
		ut_assert_nextline("Usage:");
	console_record_reset();

	return 0;
}

/**
 * check_missing() - Check the message for an address with no binary at it
 *
 * The log shows the function name only when CONFIG_LOGF_FUNC is enabled,
 * which is true of sandbox but of none of the other sandbox variants. The
 * line follows whatever the EFI subsystem reports as it starts.
 *
 * @uts: Test state
 * @addr: Address as the command was given it
 * Return: 0 if OK, 1 on failure
 */
static int check_missing(struct unit_test_state *uts, const char *addr)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_skip_to_line("%s() No UEFI binary known at %s",
				       FUNC_BOOTEFI, addr);
	else
		ut_assert_skip_to_line("No UEFI binary known at %s", addr);
	ut_assert_console_end();

	return 0;
}

/* Test 'bootefi hello', which runs the built-in hello-world application */
static int cmd_test_bootefi_base(struct unit_test_state *uts)
{
	char *old_bootargs;

	if (!IS_ENABLED(CONFIG_CMD_BOOTEFI_HELLO))
		return -EAGAIN;

	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	/* the application shows the load options, which come from bootargs */
	ut_assertok(save_var(uts, "bootargs", &old_bootargs));
	ut_assertok(env_set("bootargs", LOAD_OPTIONS));

	ut_assertok(run_command("bootefi hello", 0));

	/*
	 * the EFI subsystem logs a line or two before the application starts.
	 * UEFI requires CR LF, so each of the application's own lines ends in
	 * a carriage return which the console records: match a prefix of it
	 */
	ut_assert_skip_to_linen("Hello, world!");
	ut_assert_nextlinen("Running on UEFI ");
	ut_assert_nextlinen("Firmware vendor: ");
	ut_assert_nextlinen("Firmware revision: ");

	/* which configuration tables are present depends on the board */
	ut_assert_skip_to_linen("Load options: " LOAD_OPTIONS);

	/* the application comes from U-Boot itself, so it has no file path */
	ut_assert_nextlinen("File path: <none>");
	ut_assert_nextlinen("Boot device: ");
	ut_assert_console_end();

	ut_assertok(restore_var(uts, "bootargs", &old_bootargs));

	return 0;
}
CMD_TEST(cmd_test_bootefi_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that 'bootefi' reports an address where no binary has been loaded */
static int cmd_test_bootefi_missing(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_BOOTEFI_BINARY))
		return -EAGAIN;

	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	/* the log line follows whatever the EFI subsystem reports as it starts */
	ut_asserteq(1, run_command("bootefi " BAD_ADDR, 0));
	ut_assertok(check_missing(uts, BAD_ADDR));

	/*
	 * the address is read as far as its first character which is not a
	 * hexadecimal digit, so a word starting with one is an address
	 */
	ut_asserteq(1, run_command("bootefi fred", 0));
	ut_assertok(check_missing(uts, "fred"));

	return 0;
}
CMD_TEST(cmd_test_bootefi_missing, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that 'bootefi' shows its usage message for a bad argument */
static int cmd_test_bootefi_usage(struct unit_test_state *uts)
{
	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	/* an image address is required */
	ut_asserteq(1, run_command("bootefi", 0));
	ut_assertok(check_usage(uts));

	/*
	 * an initrd is recognised by the colon in its argument, so a '-' in
	 * its place leaves the device tree as one argument too many
	 */
	ut_asserteq(1, run_command("bootefi 1000 - 2000", 0));
	ut_assertok(check_usage(uts));

	/* the initrd address must be given */
	ut_asserteq(1, run_command("bootefi 1000 0:200 2000", 0));
	ut_assertok(check_usage(uts));

	/* at most three arguments are accepted */
	ut_asserteq(1, run_command("bootefi 1000 2000:200 3000 4000", 0));
	ut_assertok(check_usage(uts));

	if (!IS_ENABLED(CONFIG_CMD_BOOTEFI_BINARY))
		return 0;

	/* the image address must be a non-zero hexadecimal number */
	ut_asserteq(1, run_command("bootefi 0", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("bootefi zero", 0));
	ut_assertok(check_usage(uts));

	/* a size of zero is no use either */
	ut_asserteq(1, run_command("bootefi 1000:0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_bootefi_usage, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);
