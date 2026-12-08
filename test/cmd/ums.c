// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the ums command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blkmap.h>
#include <command.h>
#include <dm.h>
#include <errno.h>
#include <malloc.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Block size of the blkmap device which the partition test creates */
#define BLKSZ		512

/* Blocks in that device, enough for the GPT and one partition */
#define BLOCKS		0x100

/* Where the partition sits in that device, in bytes */
#define PART_START	0x8000
#define PART_SIZE	0x10000

/* Partition UUID, which the GPT needs and nothing here looks at */
#define PART_UUID	"4ab5f3c8-0000-4000-8000-000000000002"

/* Sectors in sandbox's first emulated MMC device, which has no image behind it */
#define MMC0_SECTORS	0x800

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
 * check_no_controller() - Check the failure to start the USB gadget
 *
 * Sandbox has no USB device controller, so the command gets as far as setting
 * up its LUNs and then stops here
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_no_controller(struct unit_test_state *uts)
{
	ut_assertok(check_log(uts, "udc_device_get_by_index",
			      "No USB device found"));
	ut_assertok(check_log(uts, " do_usb_mass_storage",
			      "Couldn't init USB controller."));
	ut_assert_console_end();

	return 0;
}

/**
 * have_tools() - Check for the commands the partition test needs
 *
 * Nothing but 'gpt write' can create a partition, so a build without it
 * cannot show what the command does with one
 *
 * Return: true if a device with a partition can be made
 */
static bool have_tools(void)
{
	return IS_ENABLED(CONFIG_CMD_BLKMAP) && IS_ENABLED(CONFIG_CMD_GPT) &&
		IS_ENABLED(CONFIG_EFI_PARTITION) &&
		IS_ENABLED(CONFIG_PARTITION_UUIDS);
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("ums - Use the UMS [USB Mass Storage]");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline(
			"ums <USB_controller> [<devtype>] <dev[:part]>  e.g. ums 0 mmc 0");
		ut_assert_nextline("    devtype defaults to mmc");
	}
	ut_assert_console_end();

	return 0;
}

/* Test exposing a whole device, with and without naming its interface */
static int cmd_test_ums_base(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ums 0 mmc 0", 0));
	ut_assert_nextline("UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count %#x",
			   MMC0_SECTORS);
	ut_assertok(check_no_controller(uts));

	/* the interface may be left out, in which case mmc is used */
	ut_asserteq(1, run_command("ums 0 0", 0));
	ut_assert_nextline("UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count %#x",
			   MMC0_SECTORS);
	ut_assertok(check_no_controller(uts));

	return 0;
}
CMD_TEST(cmd_test_ums_base, UTF_CONSOLE);

/* Test exposing several devices, each as a LUN of its own */
static int cmd_test_ums_multi(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ums 0 mmc 0,2", 0));
	ut_assert_nextline("UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count %#x",
			   MMC0_SECTORS);
	ut_assert_nextline("UMS: LUN 1, dev mmc 2, hwpart 0, sector 0x0, count %#x",
			   MMC0_SECTORS);
	ut_assertok(check_no_controller(uts));

	return 0;
}
CMD_TEST(cmd_test_ums_multi, UTF_CONSOLE);

/* Test exposing a single partition rather than the whole device */
static int cmd_test_ums_part(struct unit_test_state *uts)
{
	struct udevice *dev;
	void *mem;
	int seq;

	if (!have_tools())
		return -EAGAIN;

	mem = calloc(1, BLOCKS * BLKSZ);
	ut_assertnonnull(mem);

	ut_assertok(blkmap_create("ums", &dev));
	ut_assertok(blkmap_map_mem(dev, 0, BLOCKS, mem));
	seq = dev_seq(dev);

	ut_assertok(run_commandf(
		"gpt write blkmap %d name=data,start=%#x,size=%#x,uuid=%s",
		seq, PART_START, PART_SIZE, PART_UUID));
	ut_assert_nextline("Writing GPT: success!");
	ut_assert_console_end();

	/* the LUN covers the partition alone */
	ut_asserteq(1, run_commandf("ums 0 blkmap %d:1", seq));
	ut_assert_nextline(
		"UMS: LUN 0, dev blkmap %d, hwpart 0, sector %#x, count %#x",
		seq, PART_START / BLKSZ, PART_SIZE / BLKSZ);
	ut_assertok(check_no_controller(uts));

	/* partition 0 means the whole device */
	ut_asserteq(1, run_commandf("ums 0 blkmap %d:0", seq));
	ut_assert_nextline(
		"UMS: LUN 0, dev blkmap %d, hwpart 0, sector 0x0, count %#x",
		seq, BLOCKS);
	ut_assertok(check_no_controller(uts));

	ut_assertok(blkmap_destroy(dev));
	free(mem);

	return 0;
}
CMD_TEST(cmd_test_ums_part, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);

/* Test devices and partitions which the command cannot expose */
static int cmd_test_ums_bad(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ums 0 mmc 9", 0));
	ut_assert_nextline("** Bad device specification mmc 9 **");
	ut_assert_nextline("Couldn't find partition mmc 9");
	ut_assert_console_end();

	/* sandbox's first MMC device has no partition table */
	ut_asserteq(1, run_command("ums 0 mmc 0:1", 0));
	ut_assert_nextline("** No partition table - mmc 0 **");
	ut_assert_nextline("Couldn't find partition mmc 0:1");
	ut_assert_console_end();

	/* one bad device in a list gives up the whole command */
	ut_asserteq(1, run_command("ums 0 mmc 0,9", 0));
	ut_assert_nextline("UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count %#x",
			   MMC0_SECTORS);
	ut_assert_nextline("** Bad device specification mmc 9 **");
	ut_assert_nextline("Couldn't find partition mmc 9");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ums_bad, UTF_CONSOLE);

/* Test the usage message, which too few arguments show */
static int cmd_test_ums_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ums", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("ums 0", 0));
	ut_assertok(check_usage(uts));

	/* the command takes no options, so one is refused up front */
	ut_asserteq(1, run_command("ums -x 0 mmc 0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_ums_usage, UTF_CONSOLE);
