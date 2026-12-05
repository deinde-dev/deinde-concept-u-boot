// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the vidimg command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Test listing the formats and options */
static int cmd_test_vidimg_info(struct unit_test_state *uts)
{
	ut_assertok(run_command("vidimg info", 0));
	ut_assert_nextline("Formats:");
	ut_assert_nextline("   bmp   Windows bitmap");
	ut_assert_nextline("   jpeg  Joint Photographic Experts Group");
	ut_assert_nextline("   png   Portable Network Graphics");
	ut_assert_nextline_empty();
	ut_assert_nextline("Options:");
	ut_assert_nextline("   y  VIDEO_BMP_GZIP  Images compressed with gzip");
	ut_assert_nextline("   y  VIDEO_BMP_RLE8  BMP images with 8-bit run-length encoding");
	ut_assert_nextline("   y  BMP_16BPP       BMP images with 16 bits per pixel");
	ut_assert_nextline("   y  BMP_24BPP       BMP images with 24 bits per pixel");
	ut_assert_nextline("   y  BMP_32BPP       BMP images with 32 bits per pixel");
	ut_assert_nextline("   y  VIDEO_BLEND     Blending images which have an alpha channel");
	ut_assert_nextline_empty();
	ut_assert_nextline("Largest image after decompression: 0x100000 bytes");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_vidimg_info, UTF_CONSOLE);

/* Test the usage errors */
static int cmd_test_vidimg_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("vidimg", 0));
	ut_assert_skip_to_line("vidimg info - show the image formats and options which are available");
	ut_assert_console_end();

	ut_asserteq(1, run_command("vidimg fish", 0));
	ut_assert_skip_to_line("vidimg info - show the image formats and options which are available");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_vidimg_usage, UTF_CONSOLE);
