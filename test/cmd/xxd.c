// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the xxd command
 *
 * The command works with any filesystem, so these tests use sandbox's own
 * 'sandbox' filesystem, which reads files of the host U-Boot is running on.
 * That needs no filesystem image and no block device.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <os.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/*
 * Name of the file the tests dump. It sits in the directory U-Boot is started
 * from and begins with a dot, so that git ignores it if a test stops before
 * removing it.
 */
#define TEST_FILE	".cmd_test_xxd"

/* text which fills part of a single line of the dump */
#define TEXT		"hello world\n"
#define TEXT_SIZE	12

/*
 * The name of the function which logs a failure, right-aligned in
 * CONFIG_LOGF_FUNC_PAD (20) characters as the log emits it
 */
#define FUNC_XXD	"              do_xxd"

/* data covering the printable range and both ends of it, 20 bytes */
static const u8 binary[] = {
	0x00, 0x01, 0x02, 0x03, 0x41, 0x42, 0x43, 0x44,
	0x7e, 0x7f, 0x80, 0xfe, 0xff, 0x20, 0x30, 0x39,
	0xaa, 0x55, 0x0a, 0x0d,
};

/**
 * make_file() - Write the file which a test dumps
 *
 * @uts: Test state
 * @data: Contents for the file
 * @size: Number of bytes to write
 * Return: 0 if OK, 1 on failure
 */
static int make_file(struct unit_test_state *uts, const void *data, uint size)
{
	int fd;

	fd = os_open(TEST_FILE, OS_O_WRONLY | OS_O_CREAT | OS_O_TRUNC);
	ut_assert(fd >= 0);
	ut_asserteq(size, os_write(fd, data, size));
	ut_assertok(os_close(fd));

	return 0;
}

/**
 * check_log() - Check the next console line, which the command logs
 *
 * The log format shows the function name only when CONFIG_LOGF_FUNC is
 * enabled, so the expected line differs between the sandbox variants.
 *
 * @uts: Test state
 * @msg: Rest of the line
 * Return: 0 if OK, 1 on failure
 */
static int check_log(struct unit_test_state *uts, const char *msg)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("%s() %s", FUNC_XXD, msg);
	else
		ut_assert_nextline("%s", msg);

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
	ut_assert_nextline("xxd - Print file as hexdump to standard output");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("xxd <interface> <dev[:part]> <file>");
	ut_assert_nextline(
		"  - Print file from 'dev' on 'interface' as hexdump to standard output");
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/* Test that xxd dumps a file which does not fill a line */
static int cmd_test_xxd_base(struct unit_test_state *uts)
{
	ut_assertok(make_file(uts, TEXT, TEXT_SIZE));

	ut_assertok(run_commandf("xxd sandbox - %s", TEST_FILE));
	ut_assert_nextline(
		"00000000: 68 65 6c 6c 6f 20 77 6f 72 6c 64 0a              hello world.");
	ut_assert_console_end();

	/* the sandbox filesystem has no block device, so any device will do */
	ut_assertok(run_commandf("xxd sandbox 0:1 %s", TEST_FILE));
	ut_assert_nextline(
		"00000000: 68 65 6c 6c 6f 20 77 6f 72 6c 64 0a              hello world.");
	ut_assert_console_end();

	ut_assertok(os_unlink(TEST_FILE));

	return 0;
}
CMD_TEST(cmd_test_xxd_base, UTF_CONSOLE);

/* Test that the dump shows a byte which is not printable as a full stop */
static int cmd_test_xxd_binary(struct unit_test_state *uts)
{
	ut_assertok(make_file(uts, binary, sizeof(binary)));

	ut_assertok(run_commandf("xxd sandbox - %s", TEST_FILE));

	/* 0x7e is a tilde and 0x20 a space, so both appear as themselves */
	ut_assert_nextline(
		"00000000: 00 01 02 03 41 42 43 44 7e 7f 80 fe ff 20 30 39  ....ABCD~.... 09");

	/* the last line is padded, so that the text starts in the same column */
	ut_assert_nextline(
		"00000010: aa 55 0a 0d                                      .U..");
	ut_assert_console_end();

	ut_assertok(os_unlink(TEST_FILE));

	return 0;
}
CMD_TEST(cmd_test_xxd_binary, UTF_CONSOLE);

/* Test that an empty file is dumped as nothing at all */
static int cmd_test_xxd_empty(struct unit_test_state *uts)
{
	ut_assertok(make_file(uts, TEXT, 0));

	ut_assertok(run_commandf("xxd sandbox - %s", TEST_FILE));
	ut_assert_console_end();

	ut_assertok(os_unlink(TEST_FILE));

	return 0;
}
CMD_TEST(cmd_test_xxd_empty, UTF_CONSOLE);

/* Test that xxd complains about a file which is not there */
static int cmd_test_xxd_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_commandf("xxd sandbox - %s", TEST_FILE));
	ut_assertok(check_log(uts,
			      "File does not exist: ifname=sandbox dev=- file="
			      TEST_FILE));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_xxd_missing, UTF_CONSOLE);

/* Test that xxd complains about an interface it does not know */
static int cmd_test_xxd_baddev(struct unit_test_state *uts)
{
	ut_assertok(make_file(uts, TEXT, TEXT_SIZE));

	ut_asserteq(1, run_commandf("xxd bogus 0 %s", TEST_FILE));
	ut_assert_nextline("** Bad device specification bogus 0 **");
	ut_assert_nextline("Couldn't find partition bogus 0");
	ut_assert_console_end();

	ut_assertok(os_unlink(TEST_FILE));

	return 0;
}
CMD_TEST(cmd_test_xxd_baddev, UTF_CONSOLE);

/* Test that xxd shows its usage message when it cannot go on */
static int cmd_test_xxd_usage(struct unit_test_state *uts)
{
	/* none of the three arguments has a default */
	ut_asserteq(1, run_command("xxd sandbox -", 0));
	ut_assertok(check_usage(uts));

	/* and there is nothing to give beyond the filename */
	ut_asserteq(1, run_commandf("xxd sandbox - %s extra", TEST_FILE));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_xxd_usage, UTF_CONSOLE);

/* Test what xxd makes of an argument which looks like an option */
static int cmd_test_xxd_badopt(struct unit_test_state *uts)
{
	/*
	 * the command has no options, so the word is read as the interface;
	 * the message comes from blk_get_device_by_str() as well as from its
	 * caller
	 */
	ut_asserteq(1, run_command("xxd -l sandbox -", 0));
	ut_assert_nextline("** Bad device specification -l sandbox **");
	ut_assert_nextline("** Bad device specification -l sandbox **");
	ut_assert_nextline("Couldn't find partition -l sandbox");
	ut_assert_console_end();

	/* a filename may start with a dash */
	ut_asserteq(1, run_command("xxd sandbox - -l", 0));
	ut_assertok(check_log(uts,
			      "File does not exist: ifname=sandbox dev=- file=-l"));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_xxd_badopt, UTF_CONSOLE);
