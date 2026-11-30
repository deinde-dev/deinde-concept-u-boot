// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for loadm command
 *
 * Copyright 2022 ARM Limited
 * Copyright 2022 Linaro
 *
 * Authors:
 *   Rui Miguel Silva <rui.silva@linaro.org>
 */

#include <console.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <dm/test.h>
#include <test/test.h>
#include <test/ut.h>

#define BUF_SIZE 0x100

#define LOADM_TEST(_name, _flags)	UNIT_TEST(_name, _flags, loadm)

#define USAGE_FIRST_LINE \
	"loadm - load binary blob from source address to destination address"

#define USAGE_LAST_LINE	"     - load a binary blob from one memory " \
			"location to other from src_addr to dst_addr by " \
			"size bytes"

/* Check that a command line shows the usage message */
static int check_usage(struct unit_test_state *uts, const char *cmd)
{
	ut_asserteq(1, run_command(cmd, 0));
	ut_assert_nextline(USAGE_FIRST_LINE);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("loadm [src_addr] [dst_addr] [size]");
	ut_assert_nextline(USAGE_LAST_LINE);
	ut_assert_console_end();

	return 0;
}

/* Test the command lines which show the usage message */
static int loadm_test_params(struct unit_test_state *uts)
{
	/* the command needs all three of its arguments */
	ut_assertok(check_usage(uts, "loadm"));
	ut_assertok(check_usage(uts, "loadm 0x12345678"));
	ut_assertok(check_usage(uts, "loadm 0x12345678 0x12345678"));

	/* a fourth argument is one more than it takes */
	ut_assertok(check_usage(uts, "loadm 0x0 0x80 0x80 0x80"));

	/*
	 * the command has no options, so one is refused before it runs,
	 * rather than being read as an address of zero
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK))
		ut_assertok(check_usage(uts, "loadm -x 0x80 0x80"));

	return 0;
}
LOADM_TEST(loadm_test_params, UTF_CONSOLE);

/* Test that a length of zero is refused */
static int loadm_test_zero(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("loadm 0x12345678 0x12345678 0", 0));
	ut_assert_nextline("loadm: can not load zero bytes");
	ut_assert_console_end();

	return 0;
}
LOADM_TEST(loadm_test_zero, UTF_CONSOLE);

/* Test that the command copies the bytes it is asked to copy */
static int loadm_test_base(struct unit_test_state *uts)
{
	u8 *buf;

	buf = map_sysmem(0, BUF_SIZE);
	memset(buf, '\0', BUF_SIZE);
	memset(buf, 0xaa, BUF_SIZE / 2);

	ut_assertok(run_command("loadm 0x0 0x80 0x80", 0));
	ut_assert_nextline("loaded bin to memory: size: 128");
	ut_assert_console_end();

	/* the second half of the buffer now holds a copy of the first */
	ut_asserteq_mem(buf, buf + BUF_SIZE / 2, BUF_SIZE / 2);

	/* every address is hexadecimal, with or without the 0x */
	memset(buf + BUF_SIZE / 2, '\0', BUF_SIZE / 2);
	ut_assertok(run_command("loadm 0 80 80", 0));
	ut_assert_nextline("loaded bin to memory: size: 128");
	ut_assert_console_end();
	ut_asserteq_mem(buf, buf + BUF_SIZE / 2, BUF_SIZE / 2);

	unmap_sysmem(buf);

	return 0;
}
LOADM_TEST(loadm_test_base, UTF_CONSOLE);
