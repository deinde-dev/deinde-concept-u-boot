// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the rockusb command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

/*
 * Error the command reports when there is no USB device controller, which is
 * -ENODEV
 */
#define NO_UDC		-19

/**
 * check_log() - Check a line which pr_err() wrote
 *
 * The emitting function is shown only where CONFIG_LOGF_FUNC is set, so the
 * name must arrive already padded to CONFIG_LOGF_FUNC_PAD characters
 *
 * @uts: Test state
 * @func: Name of the emitting function, padded on the left
 * @msg: Message text
 * Return: 0 if OK, other value on error
 */
static int check_log(struct unit_test_state *uts, const char *func,
		     const char *msg)
{
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("%s() %s", func, msg);
	else
		ut_assert_nextline("%s", msg);

	return 0;
}

/**
 * check_no_udc() - Check the complaint about there being no controller
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_no_udc(struct unit_test_state *uts)
{
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assert_nextline("USB init failed: %d", NO_UDC);
	ut_assert_console_end();

	return 0;
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("rockusb - use the rockusb protocol");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline(
			"rockusb <USB_controller> <devtype> <dev[:part]>  e.g. rockusb 0 mmc 0");

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test that starting the gadget fails, since sandbox has no controller */
static int cmd_test_rockusb_base(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("rockusb 0 mmc 0", 0));
	ut_assertok(check_no_udc(uts));

	/* a controller which does not exist fails in the same place */
	ut_asserteq(1, run_command("rockusb 9 mmc 0", 0));
	ut_assertok(check_no_udc(uts));

	/*
	 * The controller number goes through simple_strtoul(), so a word
	 * which is not a number counts as controller 0
	 */
	ut_asserteq(1, run_command("rockusb first mmc 0", 0));
	ut_assertok(check_no_udc(uts));

	return 0;
}
CMD_TEST(cmd_test_rockusb_base, UTF_CONSOLE);

/*
 * Test that the device is only recorded, not looked up. rockusb_dev_init()
 * stores the type and number for the gadget to use when the host asks for a
 * transfer, so nothing here is checked before the controller is wanted
 */
static int cmd_test_rockusb_dev(struct unit_test_state *uts)
{
	/* a device type which does not exist gets as far as the controller */
	ut_asserteq(1, run_command("rockusb 0 nothing 0", 0));
	ut_assertok(check_no_udc(uts));

	/* so does a device number far beyond what sandbox has */
	ut_asserteq(1, run_command("rockusb 0 mmc 99", 0));
	ut_assertok(check_no_udc(uts));

	/* and a partition, which the gadget takes as part of the number */
	ut_asserteq(1, run_command("rockusb 0 mmc 0:1", 0));
	ut_assertok(check_no_udc(uts));

	return 0;
}
CMD_TEST(cmd_test_rockusb_dev, UTF_CONSOLE);

/* Test the usage message, which a missing or extra argument shows */
static int cmd_test_rockusb_usage(struct unit_test_state *uts)
{
	/* the command needs all three of its arguments */
	ut_asserteq(1, run_command("rockusb", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("rockusb 0", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("rockusb 0 mmc", 0));
	ut_assertok(check_usage(uts));

	/* and takes nothing beyond them */
	ut_asserteq(1, run_command("rockusb 0 mmc 0 extra", 0));
	ut_assertok(check_usage(uts));

	/* the command has no options, so one is refused before it runs */
	ut_asserteq(1, run_command("rockusb -x 0 mmc", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_rockusb_usage, UTF_CONSOLE);
