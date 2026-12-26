// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fsinfo command
 *
 * This is the block-device form of the command, from cmd/fs_legacy.c. The
 * JFFS2 command of the same name has tests of its own in test/cmd/jffs2.c,
 * under these very names; only one of the two can be built, since CMD_FSINFO
 * depends on CMD_JFFS2 being off.
 *
 * The tests use sandbox's own 'sandbox' filesystem, which reads the files of
 * the host U-Boot is running on, so they need no filesystem image. Its counts
 * are those of the host filesystem holding the current directory.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <os.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* the last line of the usage message, too long to write inline */
#define USAGE_STATS \
	"    - Print filesystem statistics (block size, total/used/free blocks)"

/**
 * check_counts() - Check the counts the command prints for the host
 *
 * The sandbox filesystem reports on the host filesystem holding the current
 * directory, so the block size and the total count are read back from the
 * host and checked exactly. The used and free counts change as the host
 * writes files, even between this check and the command's own look at them,
 * so only their form is checked.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_counts(struct unit_test_state *uts)
{
	unsigned long long blocks, bfree;
	ulong bsize;

	ut_assertok(os_statfs(".", &bsize, &blocks, &bfree));
	ut_assert_nextline("Block size: %lu bytes", bsize);
	ut_assert_nextlinen("Total blocks: %llu (%llu bytes, ", blocks,
			    blocks * bsize);
	ut_assert_nextlinen("Used blocks: ");
	ut_assert_nextlinen("Free blocks: ");
	ut_assert_console_end();

	return 0;
}

/**
 * check_usage() - Check the console holds the usage message
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("fsinfo - Print filesystem information");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fsinfo <interface> <dev[:part]>");
	ut_assert_nextline(USAGE_STATS);
	ut_assert_console_end();

	return 0;
}

/* Test that fsinfo reports the counts of the sandbox filesystem */
static int cmd_test_fsinfo_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("fsinfo sandbox -", 0));
	ut_assertok(check_counts(uts));

	/* the sandbox filesystem takes something other than '-' as well */
	ut_assertok(run_command("fsinfo sandbox x", 0));
	ut_assertok(check_counts(uts));

	return 0;
}
CMD_TEST(cmd_test_fsinfo_base, UTF_CONSOLE);

/* Test that fsinfo reports a device which is not there */
static int cmd_test_fsinfo_baddev(struct unit_test_state *uts)
{
	/* the device is looked up before any filesystem is probed */
	ut_asserteq(1, run_command("fsinfo nosuchif 0", 0));
	ut_assert_nextline("** Bad device specification nosuchif 0 **");
	ut_assert_nextline("Couldn't find partition nosuchif 0");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_fsinfo_baddev, UTF_CONSOLE);

/* Test that fsinfo shows its usage message when it cannot go on */
static int cmd_test_fsinfo_usage(struct unit_test_state *uts)
{
	/* both the interface and the device are needed */
	ut_asserteq(1, run_command("fsinfo", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("fsinfo sandbox", 0));
	ut_assertok(check_usage(uts));

	/* and there is nothing to give beyond the device */
	ut_asserteq(1, run_command("fsinfo sandbox - extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_fsinfo_usage, UTF_CONSOLE);

/* Test that fsinfo refuses an option, since it has none */
static int cmd_test_fsinfo_badopt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("fsinfo -b sandbox -", 0));
	ut_assertok(check_usage(uts));

	/* a device which looks like an option is still a device */
	ut_assertok(run_command("fsinfo sandbox -b", 0));
	ut_assertok(check_counts(uts));

	return 0;
}
CMD_TEST(cmd_test_fsinfo_badopt, UTF_CONSOLE);
