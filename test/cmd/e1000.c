// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the e1000 command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <net.h>
#include <test/cmd.h>
#include <test/ut.h>

/**
 * get_card() - Find the first e1000 card
 *
 * @devp: Returns the device, if any
 * Return: 0 if OK, -EAGAIN if the board has no e1000 card
 */
static int get_card(struct udevice **devp)
{
	if (uclass_get_device_by_name(UCLASS_ETH, "e1000#0", devp))
		return -EAGAIN;

	return 0;
}

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("e1000 - Intel e1000 controller management");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("e1000 <card#> print-mac-address");
		if (IS_ENABLED(CONFIG_E1000_SPI)) {
			ut_assert_nextline(
				"e1000 <card#> spi show [<offset> [<length>]]");
			ut_assert_nextline(
				"e1000 <card#> spi dump <addr> <offset> <length>");
			ut_assert_nextline(
				"e1000 <card#> spi program <addr> <offset> <length>");
			ut_assert_nextline("e1000 <card#> spi checksum [update]");
		}
		ut_assert_nextline("       - Manage the Intel E1000 PCI device");
	}
	ut_assert_console_end();

	return 0;
}

/* Test that the command reports the card's MAC address */
static int cmd_test_e1000_base(struct unit_test_state *uts)
{
	struct eth_pdata *plat;
	struct udevice *dev;

	if (get_card(&dev))
		return -EAGAIN;
	plat = dev_get_plat(dev);

	ut_assertok(run_command("e1000 0 print-mac-address", 0));
	ut_assert_nextline("%pM", plat->enetaddr);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_e1000_base, UTF_CONSOLE);

/* Test what the command does with a card number it cannot find */
static int cmd_test_e1000_missing(struct unit_test_state *uts)
{
	struct eth_pdata *plat;
	struct udevice *dev;

	if (get_card(&dev))
		return -EAGAIN;
	plat = dev_get_plat(dev);

	ut_asserteq(1, run_command("e1000 99 print-mac-address", 0));
	ut_assert_nextline("e1000: ERROR: No such device: e1000#99");
	ut_assert_console_end();

	/*
	 * the card number is read with dectoul(), which stops at the first
	 * character it cannot use, so a name means card 0
	 */
	ut_assertok(run_command("e1000 bogus print-mac-address", 0));
	ut_assert_nextline("%pM", plat->enetaddr);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_e1000_missing, UTF_CONSOLE);

/* Test the arguments the command refuses */
static int cmd_test_e1000_usage(struct unit_test_state *uts)
{
	struct udevice *dev;

	if (get_card(&dev))
		return -EAGAIN;

	/* the command needs a card number and something to do with it */
	ut_asserteq(1, run_command("e1000", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("e1000 0", 0));
	ut_assertok(check_usage(uts));

	/* it knows only the sub-commands in its help */
	ut_asserteq(1, run_command("e1000 0 bogus", 0));
	ut_assertok(check_usage(uts));

	/* and it has no options */
	ut_asserteq(1, run_command("e1000 -p 0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_e1000_usage, UTF_CONSOLE);
