// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the read_edid command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <display.h>
#include <dm.h>
#include <edid.h>
#include <asm/test.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the range-limits line of the emulated monitor, too long to write inline */
#define RANGE_LIMITS \
	"Monitor range limits, horizontal sync: 30-85 kHz, " \
	"vertical refresh: 50-75 Hz, max pixel clock: 150 MHz"

/**
 * check_edid() - Check the EDID which the sandbox display emulator provides
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_edid(struct unit_test_state *uts)
{
	ut_assert_nextline("EDID version: 1.3");
	ut_assert_nextline("Product ID code: 1234");
	ut_assert_nextline("Manufacturer: SBX");
	ut_assert_nextline("Serial number: 12345678");
	ut_assert_nextline("Manufactured in week: 10 year: 2026");
	ut_assert_nextline(
		"Video input definition: digital signal, voltage level 0");
	ut_assert_nextline("Monitor is RGB");
	ut_assert_nextline("Maximum visible display size: 60 cm x 34 cm");
	ut_assert_nextline(
		"Power management features: active off, no suspend, no standby");
	ut_assert_nextline("Estabilished timings:");
	ut_assert_nextline("\t640x480\t\t60 Hz (VGA)");
	ut_assert_nextline("\t800x600\t\t60 Hz (VESA)");
	ut_assert_nextline("\t1024x768\t60 Hz (VESA)");
	ut_assert_nextline("Standard timings:");
	ut_assert_nextline("\t1920x1080 \t60 Hz");
	ut_assert_nextline("\t1280x1024 \t60 Hz");
	ut_assert_nextline("\t1920x1080 \t60 Hz (detailed)");
	ut_assert_nextline("Monitor name: Sandbox LCD");
	ut_assert_nextline(RANGE_LIMITS);
	ut_assert_console_end();

	return 0;
}

/* Test the ordinary case, which prints the whole of the EDID */
static int cmd_test_read_edid_base(struct unit_test_state *uts)
{
	u8 buf[EDID_SIZE];
	struct udevice *dev;

	ut_assertok(run_command("read_edid", 0));
	ut_assertok(check_edid(uts));

	/* the emulated block must be well-formed, checksum included */
	ut_assertok(uclass_first_device_err(UCLASS_DISPLAY, &dev));
	ut_asserteq(EDID_SIZE, display_read_edid(dev, buf, sizeof(buf)));
	ut_assertok(edid_check_checksum(buf));

	return 0;
}
CMD_TEST(cmd_test_read_edid_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a display which cannot provide its EDID */
static int cmd_test_read_edid_detached(struct unit_test_state *uts)
{
	struct udevice *dev;

	ut_assertok(uclass_first_device_err(UCLASS_DISPLAY, &dev));
	sandbox_display_set_detached(dev, true);

	ut_asserteq(1, run_command("read_edid", 0));
	ut_assert_nextline("Cannot read edid: -107");
	ut_assert_console_end();

	/* plugging the monitor back in makes the command work again */
	sandbox_display_set_detached(dev, false);
	ut_assertok(run_command("read_edid", 0));
	ut_assertok(check_edid(uts));

	return 0;
}
CMD_TEST(cmd_test_read_edid_detached, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that the command takes no arguments */
static int cmd_test_read_edid_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("read_edid extra", 0));
	ut_assert_nextline("read_edid - Read and print EDID from display");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("read_edid ");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_read_edid_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
