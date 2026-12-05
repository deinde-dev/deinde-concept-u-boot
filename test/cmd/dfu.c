// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the dfu command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <env.h>
#include <spi_flash.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Two alt settings over sandbox's emulated SPI flash */
#define ALT_INFO	"u-boot raw 0x100000 0x100000;env raw 0x200000 0x10000"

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
 * setup_dfu() - Set dfu_alt_info and bind the flash the tests work on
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
static int setup_dfu(struct unit_test_state *uts, const char *alt_info,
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

/* Test listing the alt settings which dfu_alt_info describes */
static int cmd_test_dfu_base(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_dfu(uts, ALT_INFO, &old));

	ut_assertok(run_command("dfu 0 sf 0:0 list", 0));
	ut_assert_nextline("DFU alt settings list:");
	ut_assert_nextline("dev: SF alt: 0 name: u-boot layout: RAW_ADDR");
	ut_assert_nextline("dev: SF alt: 1 name: env layout: RAW_ADDR");
	ut_assert_console_end();

	/* the interface and device may come from dfu_alt_info instead */
	ut_assertok(env_set("dfu_alt_info", "sf 0:0=u-boot raw 0x100000 0x100000"));
	ut_assertok(run_command("dfu 0 list", 0));
	ut_assert_nextline("DFU alt settings list:");
	ut_assert_nextline("dev: SF alt: 0 name: u-boot layout: RAW_ADDR");
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_dfu_base, UTF_CONSOLE);

/* Test the command with no dfu_alt_info to work from */
static int cmd_test_dfu_missing(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_dfu(uts, NULL, &old));

	ut_asserteq(1, run_command("dfu 0 sf 0:0 list", 0));
	ut_assertok(check_log(uts, "dfu_init_env_entities",
			      "\"dfu_alt_info\" env variable not defined!"));
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_dfu_missing, UTF_CONSOLE);

/* Test an alt setting which names a layout the backend does not know */
static int cmd_test_dfu_bad(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_dfu(uts, "u-boot bogus 0 0", &old));

	ut_asserteq(1, run_command("dfu 0 sf 0:0 list", 0));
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
CMD_TEST(cmd_test_dfu_bad, UTF_CONSOLE);

/* Test that starting the gadget fails, since sandbox has no controller */
static int cmd_test_dfu_gadget(struct unit_test_state *uts)
{
	char *old;

	ut_assertok(setup_dfu(uts, ALT_INFO, &old));

	ut_asserteq(1, run_command("dfu 0 sf 0:0", 0));
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assertok(check_log(uts, "  run_usb_dnl_gadget",
			      "udc_device_get_by_index failed"));
	ut_assert_console_end();

	ut_assertok(env_set("dfu_alt_info", old));
	free(old);

	return 0;
}
CMD_TEST(cmd_test_dfu_gadget, UTF_CONSOLE);

/**
 * check_usage() - Check the usage message
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("dfu - Device Firmware Upgrade");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_skip_to_line("    [list] - list available alt settings");

		/* the help text ends in a newline, so a blank line follows */
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test the usage message, which an argument short of the minimum shows */
static int cmd_test_dfu_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("dfu", 0));
	ut_assertok(check_usage(uts));

	/* the command takes no options, so one is refused up front */
	ut_asserteq(1, run_command("dfu -x 0 sf 0:0 list", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_dfu_usage, UTF_CONSOLE);
