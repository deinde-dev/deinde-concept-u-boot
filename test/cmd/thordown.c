// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the thordown command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <spi_flash.h>
#include <test/cmd.h>
#include <test/ut.h>

/* An alt setting over sandbox's emulated SPI flash */
#define ALT_INFO	"u-boot raw 0x100000 0x100000"

/* Line the command prints before it does anything */
#define BANNER		"TIZEN \"THOR\" Downloader"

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
 * setup_thor() - Set dfu_alt_info and bind the flash the tests work on
 *
 * The SPI flash is created the first time anything looks it up, which prints
 * a detection message. Do that here, so that each test sees the same output
 * whatever ran before it.
 *
 * @uts: Test state
 * @alt_info: Value for dfu_alt_info, or NULL to leave it unset
 * @oldp: Returns the previous value of dfu_alt_info, to be freed by the caller
 * Return: 0 if OK, other value on error
 */
static int setup_thor(struct unit_test_state *uts, const char *alt_info,
		      char **oldp)
{
	const char *old = env_get("dfu_alt_info");
	struct udevice *dev;

	*oldp = old ? strdup(old) : NULL;
	ut_assertok(env_set("dfu_alt_info", alt_info));
	ut_assertok(spi_flash_probe_bus_cs(0, 0, &dev));
	console_record_reset();

	return 0;
}

/*
 * Test the command with alt settings it can use. Sandbox has no USB device
 * controller, so it gets as far as asking for one
 */
static int cmd_test_thordown_base(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_thor(uts, ALT_INFO, &old));

	ut_asserteq(1, run_command("thordown 0 sf 0:0", 0));
	ut_assert_nextline(BANNER);
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assertok(check_log(uts, "        do_thor_down",
			      "USB init failed: -19"));
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_thordown_base, UTF_CONSOLE);

/* Test the command with no dfu_alt_info to work from */
static int cmd_test_thordown_noalt(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_thor(uts, NULL, &old));

	ut_asserteq(1, run_command("thordown 0 sf 0:0", 0));
	ut_assert_nextline(BANNER);
	ut_assertok(check_log(uts, "dfu_init_env_entities",
			      "\"dfu_alt_info\" env variable not defined!"));
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_thordown_noalt, UTF_CONSOLE);

/* Test an alt setting which names a layout the backend does not know */
static int cmd_test_thordown_bad(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_thor(uts, "u-boot bogus 0 0", &old));

	ut_asserteq(1, run_command("thordown 0 sf 0:0", 0));
	ut_assert_nextline(BANNER);
	ut_assert_nextline(
		"dfu_fill_entity_sf: Memory layout (bogus) not supported!");
	ut_assertok(check_log(uts, "dfu_init_env_entities",
			      "DFU entities configuration failed: -1"));
	ut_assertok(check_log(uts, "dfu_init_env_entities",
			      "(partition table does not match dfu_alt_info?)"));
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_thordown_bad, UTF_CONSOLE);

/**
 * check_usage() - Check the usage message
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("thordown - TIZEN \"THOR\" downloader");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_skip_to_line("\tattached to interface <interface>");

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test the usage message, which too few arguments shows */
static int cmd_test_thordown_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("thordown 0 sf", 0));
	ut_assertok(check_usage(uts));

	/* the command takes no options, so one is refused up front */
	ut_asserteq(1, run_command("thordown -x 0 sf 0:0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_thordown_usage, UTF_CONSOLE);
