// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the misc command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dm.h>
#include <errno.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the misc device of the sandbox devicetree, which offers read and write */
#define DEV		"misc-test"

/* the second device using the same driver, which ends the listing */
#define DEV2		"syscon-reset-test"

/* a misc device whose driver provides no operations at all */
#define NOOPS_DEV	"clk-test"

/* a device name which nothing provides */
#define NODEV		"nodev"

/* memory the test moves bytes through, clear of the addresses others use */
#define BUF_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x1000000)

/* offset of the MAC address which the sandbox driver sets up, and its length */
#define MAC_OFFSET	0x10
#define MAC_LEN		6

/* an offset the test may write to without disturbing that MAC address */
#define SCRATCH		0x20

/* the two heading lines of the listing */
#define HEAD_LINE	"Device               Index     Driver"
#define RULE_LINE	"-------------------------------------"

/* the lines of the usage message, too long to write out where they are used */
#define HELP_HEAD	"misc - Access miscellaneous devices with MISC " \
			"uclass driver APIs"
#define HELP_LIST	"misc list                       - list all " \
			"miscellaneous devices"
#define HELP_READ	"misc read  name offset addr len - read `len' " \
			"bytes starting at"
#define HELP_WRITE	"misc write name offset addr len - write `len' " \
			"bytes starting at"
#define HELP_OFFSET	"\t\t\t\t  `offset' of device `name'"
#define HELP_TO		"\t\t\t\t  to memory at `addr'"
#define HELP_FROM	"\t\t\t\t  from memory at `addr'"

/**
 * check_usage() - Check the usage message the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(HELP_HEAD);
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline(HELP_LIST);
		ut_assert_nextline(HELP_READ);
		ut_assert_nextline(HELP_OFFSET);
		ut_assert_nextline(HELP_TO);
		ut_assert_nextline(HELP_WRITE);
		ut_assert_nextline(HELP_OFFSET);
		ut_assert_nextline(HELP_FROM);
	}
	ut_assert_console_end();

	return 0;
}

/* Test the device listing */
static int cmd_test_misc_base(struct unit_test_state *uts)
{
	struct udevice *dev, *dev2;

	ut_assertok(uclass_get_device_by_name(UCLASS_MISC, DEV, &dev));
	ut_assertok(uclass_get_device_by_name(UCLASS_MISC, DEV2, &dev2));

	/* probing the two devices says nothing the listing is about */
	console_record_reset();

	ut_assertok(run_command("misc list", 0));
	ut_assert_nextline(HEAD_LINE);
	ut_assert_nextline(RULE_LINE);

	/*
	 * Which devices are in the uclass depends on the sandbox variant, so
	 * check the two this file knows about, each formatted as the command
	 * formats it. The second is the last device of the listing
	 */
	ut_assert_skip_to_line("%-20s %5d %10s", dev->name, dev_seq(dev),
			       dev->driver->name);
	ut_assert_skip_to_line("%-20s %5d %10s", dev2->name, dev_seq(dev2),
			       dev2->driver->name);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_misc_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test reading bytes from a device into memory */
static int cmd_test_misc_read(struct unit_test_state *uts)
{
	static const u8 mac[MAC_LEN] = { 0x02, 0x00, 0x11, 0x22, 0x33, 0x46 };
	u8 *buf = map_sysmem(BUF_ADDR, MAC_LEN);

	/*
	 * The driver puts the MAC address of one of the emulated Ethernet
	 * devices at MAC_OFFSET, so that is a known set of bytes to read
	 */
	memset(buf, 0, MAC_LEN);
	ut_assertok(run_commandf("misc read %s %x %lx %x", DEV, MAC_OFFSET,
				 BUF_ADDR, MAC_LEN));
	ut_assert_console_end();
	ut_asserteq_mem(mac, buf, MAC_LEN);
	unmap_sysmem(buf);

	return 0;
}
CMD_TEST(cmd_test_misc_read, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test writing bytes from memory to a device, then reading them back */
static int cmd_test_misc_write(struct unit_test_state *uts)
{
	static const u8 pattern[4] = { 0xab, 0xcd, 0xef, 0x01 };
	u8 *buf = map_sysmem(BUF_ADDR, sizeof(pattern) * 2);

	memcpy(buf, pattern, sizeof(pattern));
	ut_assertok(run_commandf("misc write %s %x %lx %zx", DEV, SCRATCH,
				 BUF_ADDR, sizeof(pattern)));
	ut_assert_console_end();

	/* read it back into the bytes which follow, so both can be compared */
	memset(buf + sizeof(pattern), 0, sizeof(pattern));
	ut_assertok(run_commandf("misc read %s %x %lx %zx", DEV, SCRATCH,
				 BUF_ADDR + sizeof(pattern),
				 sizeof(pattern)));
	ut_assert_console_end();
	ut_asserteq_mem(pattern, buf + sizeof(pattern), sizeof(pattern));
	unmap_sysmem(buf);

	return 0;
}
CMD_TEST(cmd_test_misc_write, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a device name which nothing provides */
static int cmd_test_misc_nodev(struct unit_test_state *uts)
{
	ut_asserteq(1, run_commandf("misc read %s 0 %lx 4", NODEV, BUF_ADDR));
	ut_assert_nextline("Unable to find device %s", NODEV);
	ut_assert_nextline("Command 'read' failed: Error %d", -ENODEV);
	ut_assert_console_end();

	ut_asserteq(1, run_commandf("misc write %s 0 %lx 4", NODEV, BUF_ADDR));
	ut_assert_nextline("Unable to find device %s", NODEV);
	ut_assert_nextline("Command 'write' failed: Error %d", -ENODEV);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_misc_nodev, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test a device whose driver offers neither read nor write */
static int cmd_test_misc_nosys(struct unit_test_state *uts)
{
	struct udevice *dev;

	/* the device is in the uclass only to be found by name */
	if (uclass_get_device_by_name(UCLASS_MISC, NOOPS_DEV, &dev))
		return -EAGAIN;
	console_record_reset();

	/* a missing method is reported but is not a failure */
	ut_assertok(run_commandf("misc read %s 0 %lx 4", NOOPS_DEV, BUF_ADDR));
	ut_assert_nextline("The device does not support read");
	ut_assert_console_end();

	ut_assertok(run_commandf("misc write %s 0 %lx 4", NOOPS_DEV,
				 BUF_ADDR));
	ut_assert_nextline("The device does not support write");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_misc_nosys, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the command lines the command refuses */
static int cmd_test_misc_usage(struct unit_test_state *uts)
{
	/* the command needs a sub-command */
	ut_asserteq(1, run_command("misc", 0));
	ut_assertok(check_usage(uts));

	/* an unknown sub-command shows the usage message too */
	ut_asserteq(1, run_command("misc bad", 0));
	ut_assertok(check_usage(uts));

	/* list takes no arguments of its own */
	ut_asserteq(1, run_command("misc list extra", 0));
	ut_assertok(check_usage(uts));

	/* read and write need all four of theirs */
	ut_asserteq(1, run_command("misc read", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("misc read %s %x %lx", DEV, MAC_OFFSET,
				    BUF_ADDR));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("misc write", 0));
	ut_assertok(check_usage(uts));

	/* and the command itself takes no more words than write needs */
	ut_asserteq(1, run_commandf("misc write %s %x %lx %x extra", DEV,
				    SCRATCH, BUF_ADDR, 4));
	ut_assertok(check_usage(uts));

	/*
	 * The command has no options, so the framework refuses one given in
	 * the place of a sub-command's first argument. Without the check the
	 * handler sees it as the name of a device which does not exist
	 */
	ut_asserteq(1, run_commandf("misc read -x 0 %lx 4", BUF_ADDR));
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_assertok(check_usage(uts));
	} else {
		ut_assert_nextline("Unable to find device -x");
		ut_assert_nextline("Command 'read' failed: Error %d", -ENODEV);
		ut_assert_console_end();
	}

	return 0;
}
CMD_TEST(cmd_test_misc_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
