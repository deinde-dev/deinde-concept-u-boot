// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the ufs command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <command.h>
#include <dm.h>
#include <dm/lists.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the only line of the help text, which ends the usage message */
#define UFS_USAGE_LAST	"ufs init [dev] - init UFS subsystem"

/* what the driver reports once the emulated controller has started */
#define UFS_PWR_INFO	"sandbox_ufs ufs-test: [RX, TX]: gear=[3, 3], " \
	"lane[2, 2], pwr[FAST MODE, FAST MODE], rate = 2"

/* how the emulated logical unit identifies itself, after its number */
#define UFS_DRIVE	"(0:0) Vendor: SANDBOX Prod.: UFS DISK Rev: 1.0"

/**
 * check_usage() - Check that the command has shown its usage message
 *
 * @uts: Test state
 * Return: 0 if the message is there, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("ufs - UFS sub-system");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(UFS_USAGE_LAST);
	ut_assert_console_end();

	return 0;
}

/*
 * Test starting every controller. The emulated one is disabled in the test
 * devicetree, so there is nothing to start and nothing to say about it
 */
static int cmd_test_ufs_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("ufs init", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ufs_base, UTF_CONSOLE);

/* Test starting the emulated controller and then finding its logical unit */
static int cmd_test_ufs_init(struct unit_test_state *uts)
{
	struct udevice *dev, *scsi, *blk;
	struct blk_desc *desc;
	ofnode node;

	if (!IS_ENABLED(CONFIG_UFS_SANDBOX))
		return -EAGAIN;

	/*
	 * The controller is disabled in the devicetree, since a working one
	 * adds a SCSI device to every scan, so bind it here
	 */
	node = ofnode_path("/ufs-test");
	ut_assert(ofnode_valid(node));
	ut_assertok(lists_bind_fdt(gd->dm_root, node, &dev, NULL, false));

	/* starting it brings the link up and reports the power mode */
	ut_assertok(run_command("ufs init 0", 0));
	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("ufshcd_print_pwr_info() " UFS_PWR_INFO);
	else
		ut_assert_nextline(UFS_PWR_INFO);
	ut_assert_console_end();

	/* a controller which has started is not started again */
	ut_assertok(run_command("ufs init 0", 0));
	ut_assertok(run_command("ufs init", 0));
	ut_assert_console_end();

	/*
	 * The logical unit is now reachable through SCSI. The scan lists the
	 * sandbox SCSI drive first, so look up the number this one gets
	 */
	ut_assertok(run_command("scsi scan", 0));
	ut_assertok(device_find_first_child_by_uclass(dev, UCLASS_SCSI,
						      &scsi));
	ut_assertok(device_find_first_child_by_uclass(scsi, UCLASS_BLK, &blk));
	desc = dev_get_uclass_plat(blk);
	ut_assert_skip_to_line("  Device %d: " UFS_DRIVE, desc->devnum);
	ut_assert_nextline("            Type: Hard Disk");
	ut_assert_nextline("            Capacity: 1.0 MB = 0.0 GB (2048 x 512)");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ufs_init, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test starting a controller which is not there */
static int cmd_test_ufs_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("ufs init 3", 0));
	ut_assert_nextline(
		"Cannot initialise UFS device 3 (err=-19: No such device)");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_ufs_missing, UTF_CONSOLE);

/* Test the command lines which the command refuses */
static int cmd_test_ufs_usage(struct unit_test_state *uts)
{
	/* a sub-command is needed */
	ut_asserteq(1, run_command("ufs", 0));
	ut_assertok(check_usage(uts));

	/* and it must be one the command knows */
	ut_asserteq(1, run_command("ufs bogus", 0));
	ut_assertok(check_usage(uts));

	/* an option is not a sub-command */
	ut_asserteq(1, run_command("ufs -x", 0));
	ut_assertok(check_usage(uts));

	/* init takes at most one argument */
	ut_asserteq(1, run_command("ufs init 0 extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_ufs_usage, UTF_CONSOLE);
