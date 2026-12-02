// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the ubifs commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <test/cmd.h>
#include <test/ut.h>

/*
 * Sandbox has no UBIFS filesystem to mount, since making one needs
 * mkfs.ubifs and U-Boot can only read UBIFS. So these tests cover the
 * argument handling of each command, the check it makes for a mounted
 * volume and the errors it reports. No UBI device is attached, so no memory
 * is read or written at any address the tests give.
 */

/* message shown by ubifsls and ubifsload when no volume is mounted */
#define NOT_MOUNTED "UBIFS not mounted, use ubifsmount to mount volume first!"

/**
 * ubifs_reset() - Forget a mount attempt
 *
 * The command keeps a static flag saying whether UBIFS is initialised, which
 * a failed mount sets along with a successful one. Put it back, so that the
 * tests which follow see the state this one started in.
 *
 * Return: 0 if OK, other value on error
 */
static int ubifs_reset(struct unit_test_state *uts)
{
	ut_assertok(run_command("ubifsumount", 0));
	ut_assert_console_end();

	return 0;
}

/* Test mounting a volume which is not there */
static int cmd_test_ubifsmount_base(struct unit_test_state *uts)
{
	/* with no UBI device attached the volume cannot be opened */
	ut_asserteq(1, run_command("ubifsmount ubi0:rootfs", 0));

	/*
	 * the UBIFS error line in front of this comes from log_err(), so it
	 * carries the function name where CONFIG_LOGF_FUNC is enabled
	 */
	ut_assert_skip_to_line(
		"Error reading superblock on volume 'ubi0:rootfs' errno=-19!");
	ut_assert_console_end();

	ut_assertok(ubifs_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_ubifsmount_base, UTF_CONSOLE);

/* Test a volume name which UBIFS refuses, and a missing one */
static int cmd_test_ubifsmount_bad(struct unit_test_state *uts)
{
	/* a name not starting with 'ubi' is refused before any device */
	ut_asserteq(1, run_command("ubifsmount rootfs", 0));
	ut_assert_skip_to_line(
		"Error reading superblock on volume 'rootfs' errno=-22!");
	ut_assert_console_end();

	ut_assertok(ubifs_reset(uts));

	/* the volume name is required */
	ut_asserteq(1, run_command("ubifsmount", 0));
	ut_assert_nextline("ubifsmount - mount UBIFS volume");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("ubifsmount <volume-name>");
	ut_assert_nextline("    - mount 'volume-name' volume");
	ut_assert_console_end();

	/* and only one is accepted */
	ut_asserteq(1, run_command("ubifsmount ubi0:rootfs extra", 0));
	ut_assert_nextline("ubifsmount - mount UBIFS volume");
	ut_assert_skip_to_line("    - mount 'volume-name' volume");
	ut_assert_console_end();

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than being read as a volume name
	 */
	ut_asserteq(1, run_command("ubifsmount -x", 0));
	ut_assert_nextline("ubifsmount - mount UBIFS volume");
	ut_assert_skip_to_line("    - mount 'volume-name' volume");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ubifsmount_bad, UTF_CONSOLE);

/* Test unmounting, with and without a mount attempt first */
static int cmd_test_ubifsumount_base(struct unit_test_state *uts)
{
	/* with nothing mounted there is nothing to unmount */
	ut_asserteq(1, run_command("ubifsumount", 0));
	ut_assert_nextline("No UBIFS volume mounted!");
	ut_assert_console_end();

	/* a failed mount leaves UBIFS initialised, so this one succeeds */
	ut_asserteq(1, run_command("ubifsmount ubi0:rootfs", 0));
	console_record_reset();
	ut_assertok(run_command("ubifsumount", 0));
	ut_assert_console_end();

	/* the state is then as it was at the start */
	ut_asserteq(1, run_command("ubifsumount", 0));
	ut_assert_nextline("No UBIFS volume mounted!");
	ut_assert_console_end();

	/* the command takes no argument */
	ut_asserteq(1, run_command("ubifsumount now", 0));
	ut_assert_nextline("ubifsumount - unmount UBIFS volume");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("ubifsumount     - unmount current volume");
	ut_assert_console_end();

	/* nor an option, which is refused before the handler runs */
	ut_asserteq(1, run_command("ubifsumount -f", 0));
	ut_assert_nextline("ubifsumount - unmount UBIFS volume");
	ut_assert_skip_to_line("ubifsumount     - unmount current volume");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ubifsumount_base, UTF_CONSOLE);

/* Test listing without a mounted volume */
static int cmd_test_ubifsls_base(struct unit_test_state *uts)
{
	/* nothing can be listed until a volume is mounted */
	ut_asserteq(1, run_command("ubifsls", 0));
	ut_assert_nextline(NOT_MOUNTED);
	ut_assert_console_end();

	/* the check comes first, so a directory makes no difference */
	ut_asserteq(1, run_command("ubifsls /boot", 0));
	ut_assert_nextline(NOT_MOUNTED);
	ut_assert_console_end();

	/* only one directory is accepted */
	ut_asserteq(1, run_command("ubifsls /boot /root", 0));
	ut_assert_nextline("ubifsls - list files in a directory");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("ubifsls [directory]");
	ut_assert_nextline("    - list files in a 'directory' (default '/')");
	ut_assert_console_end();

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than being read as a directory name
	 */
	ut_asserteq(1, run_command("ubifsls -a", 0));
	ut_assert_nextline("ubifsls - list files in a directory");
	ut_assert_skip_to_line("    - list files in a 'directory' (default '/')");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ubifsls_base, UTF_CONSOLE);

/* Test loading without a mounted volume */
static int cmd_test_ubifsload_base(struct unit_test_state *uts)
{
	/* nothing can be read until a volume is mounted */
	ut_asserteq(1, run_command("ubifsload 1000 /boot/zImage", 0));
	ut_assert_nextline(NOT_MOUNTED);
	ut_assert_console_end();

	/* the check comes before the arguments are looked at */
	ut_asserteq(1, run_command("ubifsload", 0));
	ut_assert_nextline(NOT_MOUNTED);
	ut_assert_console_end();

	/* three arguments are the most the command takes */
	ut_asserteq(1, run_command("ubifsload 1000 zImage 100 extra", 0));
	ut_assert_nextline("ubifsload - load file from an UBIFS filesystem");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("ubifsload <addr> <filename> [bytes]");
	ut_assert_nextline("    - load file 'filename' to address 'addr'");
	ut_assert_console_end();

	/*
	 * The command takes no options, so one is refused before the handler
	 * runs, rather than being read as an address
	 */
	ut_asserteq(1, run_command("ubifsload -v 1000 zImage", 0));
	ut_assert_nextline("ubifsload - load file from an UBIFS filesystem");
	ut_assert_skip_to_line("    - load file 'filename' to address 'addr'");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ubifsload_base, UTF_CONSOLE);
