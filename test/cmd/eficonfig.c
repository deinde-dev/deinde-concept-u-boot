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

/* the secure-boot entry, which is there only where secure boot is enabled */
#if IS_ENABLED(CONFIG_EFI_SECURE_BOOT)
#define SECURE_BOOT_ITEM	".*Secure Boot Configuration"
#else
#define SECURE_BOOT_ITEM	""
#endif

/* the menu entries, in the order the command lists them */
#define MENU_ITEMS \
	"Add Boot Option.*Edit Boot Option.*Change Boot Order" \
	".*Delete Boot Option" SECURE_BOOT_ITEM ".*Quit"

/* keys the menu reads: ^N moves down, Enter selects, ^C leaves the menu */
#define KEY_DOWN	"\x0e"
#define KEY_SELECT	"\n"
#define KEY_QUIT	"\x03"

/* the secure-boot entry is the fifth of the top-level menu */
#define KEYS_TO_SECURE_BOOT \
	KEY_DOWN KEY_DOWN KEY_DOWN KEY_DOWN KEY_SELECT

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

/* Test the secure-boot key configuration menu */
static int cmd_test_eficonfig_sbkey(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_SECURE_BOOT))
		return -EAGAIN;

	/* the terminal-size query writes escape characters to the console */
	efi_console_set_ansi(false);

	/* the first run starts the EFI subsystem, whose messages are noise */
	ut_asserteq(1, console_in_puts(KEY_QUIT));
	ut_assertok(run_command("eficonfig", 0));
	console_record_reset();

	/*
	 * select the secure-boot entry, then leave that menu and the
	 * top-level one
	 */
	ut_asserteq(7, console_in_puts(KEYS_TO_SECURE_BOOT KEY_QUIT KEY_QUIT));
	ut_assertok(run_command("eficonfig", 0));

	/* each menu is drawn with the cursor moved about, so it is one line */
	ut_assert_skip_to_line(
		"  ** UEFI Secure Boot Key Configuration (SecureBoot : OFF) **");
	ut_assert_nextline_regex(
		"Press UP/DOWN to move, ENTER to select, ESC to quit.*"
		"PK.*KEK.*db.*dbx.*Quit");

	return 0;
}
CMD_TEST(cmd_test_eficonfig_sbkey, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test the menu for one of the signature databases */
static int cmd_test_eficonfig_sbkey_pk(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_SECURE_BOOT))
		return -EAGAIN;

	efi_console_set_ansi(false);

	ut_asserteq(1, console_in_puts(KEY_QUIT));
	ut_assertok(run_command("eficonfig", 0));
	console_record_reset();

	/* PK is the first entry of the secure-boot menu */
	ut_asserteq(9, console_in_puts(KEYS_TO_SECURE_BOOT KEY_SELECT
				       KEY_QUIT KEY_QUIT KEY_QUIT));
	ut_assertok(run_command("eficonfig", 0));

	ut_assert_skip_to_line("  ** Configure PK **");
	ut_assert_nextline_regex(
		"Press UP/DOWN to move, ENTER to select, ESC to quit.*"
		"Enroll New Key.*Show Signature Database.*Quit");

	return 0;
}
CMD_TEST(cmd_test_eficonfig_sbkey_pk, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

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
