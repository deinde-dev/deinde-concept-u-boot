// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efidebug command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <test/cmd.h>
#include <test/ut.h>

/**
 * efi_setup() - Bring the EFI subsystem up before the command under test
 *
 * Each test has an EFI state of its own, so its first efidebug command calls
 * efi_init_obj_list(), which emits log output of its own. A test which asserts
 * on the console has to get that out of the way first.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int efi_setup(struct unit_test_state *uts)
{
	ut_assertok(run_command("efidebug defaults", 0));
	console_record_reset();

	return 0;
}

/* Check the sub-commands which show information about the EFI environment */
static int cmd_test_efidebug_base(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the default filename and the PXE architecture depend on the board */
	ut_assertok(run_command("efidebug defaults", 0));
	ut_assert_nextlinen("Default boot path: EFI\\BOOT\\BOOT");
	ut_assert_nextlinen("PXE arch: 0x");
	ut_assert_console_end();

	/* nothing has been loaded, so there are no images to show */
	ut_assertok(run_command("efidebug images", 0));
	ut_assert_console_end();

	/*
	 * each table is shown as its address, its GUID and its name; which
	 * tables are present depends on the board
	 */
	ut_assertok(run_command("efidebug tables", 0));
	ut_assert_nextline_regex("^[0-9a-f]+  [0-9a-f]+-[0-9a-f]+-");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug drivers' and 'efidebug dh' */
static int cmd_test_efidebug_handles(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the drivers are all built in, so only the heading is predictable */
	ut_assertok(run_command("efidebug drivers", 0));
	ut_assert_nextlinen("Driver");
	ut_assert_nextlinen("======");
	console_record_reset();

	/* each handle is shown as a blank line, then its address */
	ut_assertok(run_command("efidebug dh", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline_regex("^[0-9a-f]+");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_handles, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug media' */
static int cmd_test_efidebug_media(struct unit_test_state *uts)
{
	/*
	 * without the uclass the command cannot look up its devices, so it
	 * reports 'Cannot get EFI media uclass' and fails
	 */
	if (!IS_ENABLED(CONFIG_EFI_MEDIA))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug media", 0));
	ut_assert_nextline("Device               Media type       Device Path");
	ut_assert_nextline("-------------------  ---------------  -----------");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_media, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug memmap' and its option */
static int cmd_test_efidebug_memmap(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_assertok(run_command("efidebug memmap", 0));
	ut_assert_nextline("Type                    Start            End              Attributes");
	ut_assert_nextline("======================= ================ ================ ==========");
	console_record_reset();

	/* -s sorts the entries by address */
	ut_assertok(run_command("efidebug memmap -s", 0));
	ut_assert_nextline("Type                    Start            End              Attributes");
	ut_assert_nextline("======================= ================ ================ ==========");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_memmap, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check the error paths of 'efidebug memmap' */
static int cmd_test_efidebug_memmap_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_asserteq(1, run_command("efidebug memmap -x", 0));
	ut_assert_nextline("Unknown option: -x");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	/* an option after the first one is checked as well */
	ut_asserteq(1, run_command("efidebug memmap -s -x", 0));
	ut_assert_nextline("Unknown option: -x");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug memmap fred", 0));
	ut_assert_nextline("Too many arguments");
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_memmap_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug query' */
static int cmd_test_efidebug_query(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	/* the sizes depend on how much of the variable store is in use */
	ut_assertok(run_command("efidebug query -bs", 0));
	ut_assert_nextlinen("Max storage size ");
	ut_assert_nextlinen("Remaining storage size ");
	ut_assert_nextlinen("Max variable size ");
	ut_assert_console_end();

	/* without an attribute there is nothing to ask about */
	ut_asserteq(1, run_command("efidebug query", 0));
	ut_assert_nextline("Error: Cannot query UEFI variables, r = 2");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efidebug_query, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug log' */
static int cmd_test_efidebug_log(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	if (IS_ENABLED(CONFIG_EFI_LOG)) {
		/* the log holds whatever the run has done so far */
		ut_assertok(run_command("efidebug log", 0));
		ut_assert_nextlinen("EFI log (size ");
		console_record_reset();
	} else {
		ut_asserteq(1, run_command("efidebug log", 0));
		ut_assert_nextline(
			"Please enable CONFIG_EFI_LOG to use the log");
		ut_assert_console_end();
	}

	return 0;
}
CMD_TEST(cmd_test_efidebug_log, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check 'efidebug ecpt' */
static int cmd_test_efidebug_ecpt(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_ECPT))
		return -EAGAIN;
	ut_assertok(efi_setup(uts));

	/* each profile is shown as its GUID and its name */
	ut_assertok(run_command("efidebug ecpt", 0));
	ut_assert_nextline_regex("^[0-9a-f]+-[0-9a-f]+-.*  EFI ");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_ecpt, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Check that a missing or unknown sub-command shows the usage message */
static int cmd_test_efidebug_err(struct unit_test_state *uts)
{
	ut_assertok(efi_setup(uts));

	ut_asserteq(1, run_command("efidebug", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP))
		ut_assert_nextline("Usage:");
	console_record_reset();

	ut_asserteq(1, run_command("efidebug fred", 0));
	ut_assert_nextline("efidebug - Configure UEFI environment");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_efidebug_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);
