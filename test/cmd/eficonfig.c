// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the eficonfig command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <console.h>
#include <efi_loader.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* the menu entries, in the order the command lists them */
#define MENU_ITEMS \
	"Add Boot Option.*Edit Boot Option.*Change Boot Order" \
	".*Delete Boot Option.*Quit"

/* Test the menu which the command draws */
static int cmd_test_eficonfig_menu(struct unit_test_state *uts)
{
	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	/*
	 * the escape key leaves the menu, so the command returns; this first
	 * run starts the EFI subsystem, whose own messages are beside the
	 * point here
	 */
	ut_asserteq(1, console_in_puts("\x1b"));
	ut_assertok(run_command("eficonfig", 0));
	console_record_reset();

	/* the menu is drawn with the cursor moved about, so it is one line */
	ut_asserteq(1, console_in_puts("\x1b"));
	ut_assertok(run_command("eficonfig", 0));
	ut_assert_skipline();
	ut_assert_nextline("  ** UEFI Maintenance Menu **");
	ut_assert_nextline_regex(
		"Press UP/DOWN to move, ENTER to select, ESC to quit.*"
		MENU_ITEMS);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_eficonfig_menu, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test the command lines which show the usage message */
static int cmd_test_eficonfig_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("eficonfig extra", 0));
	ut_assert_nextline(
		"eficonfig - provide menu-driven UEFI variable maintenance interface");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("eficonfig ");
	}
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_eficonfig_usage, UTF_CONSOLE);
