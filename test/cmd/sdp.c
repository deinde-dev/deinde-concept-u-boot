// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sdp command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <test/cmd.h>
#include <test/ut.h>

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
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("sdp - Serial Downloader Protocol");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("sdp <USB_controller>");
		ut_assert_nextline(
			"  - serial downloader protocol via <USB_controller>");

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test that starting the gadget fails, since sandbox has no controller */
static int cmd_test_sdp_base(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("sdp 0", 0));
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assert_console_end();

	/* a controller which does not exist fails in the same place */
	ut_asserteq(1, run_command("sdp 9", 0));
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assert_console_end();

	/*
	 * The controller number goes through simple_strtoul(), so a word
	 * which is not a number counts as controller 0
	 */
	ut_asserteq(1, run_command("sdp first", 0));
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sdp_base, UTF_CONSOLE);

/* Test the usage message, which a missing or extra argument shows */
static int cmd_test_sdp_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("sdp", 0));
	ut_assertok(check_usage(uts));

	/* the command takes the controller number and nothing else */
	ut_asserteq(1, run_command("sdp 0 1", 0));
	ut_assertok(check_usage(uts));

	/* the command takes no options, so one is refused up front */
	ut_asserteq(1, run_command("sdp -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_sdp_usage, UTF_CONSOLE);
