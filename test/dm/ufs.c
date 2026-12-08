// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the emulated UFS controller
 *
 * These run the real UFS driver against the sandbox emulator, so they cover
 * link startup, the device-management requests and the SCSI transport as well
 * as the block interface.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <dm.h>
#include <scsi.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dm/test.h>
#include <test/test.h>
#include <test/ut.h>

/* the emulator provides this much unless told otherwise */
#define UFS_TEST_BLOCKS		2048
#define UFS_TEST_BLOCK_SIZE	512

/* what the driver reports once it has set the fastest power mode */
#define UFS_PWR_INFO	"sandbox_ufs ufs-test: [RX, TX]: gear=[3, 3], " \
	"lane[2, 2], pwr[FAST MODE, FAST MODE], rate = 2"

/**
 * start_ufs() - Bind and start the emulated controller
 *
 * The test devicetree has the controller disabled, since a working one adds
 * a SCSI device to every scan, so bind it here and probe it. Probing brings
 * the link up and prints the power mode which was set.
 *
 * @uts: Test state
 * @devp: Returns the controller
 * Return: 0 if OK, 1 on failure
 */
static int start_ufs(struct unit_test_state *uts, struct udevice **devp)
{
	struct udevice *dev;
	ofnode node;

	node = ofnode_path("/ufs-test");
	ut_assert(ofnode_valid(node));
	ut_assertok(lists_bind_fdt(gd->dm_root, node, &dev, NULL, false));
	ut_assertok(device_probe(dev));

	if (IS_ENABLED(CONFIG_LOGF_FUNC))
		ut_assert_nextline("ufshcd_print_pwr_info() " UFS_PWR_INFO);
	else
		ut_assert_nextline(UFS_PWR_INFO);
	ut_assert_console_end();
	*devp = dev;

	return 0;
}

/**
 * get_blk() - Start the controller, scan it and return its block device
 *
 * @uts: Test state
 * @blkp: Returns the block device for the logical unit
 * Return: 0 if OK, 1 on failure
 */
static int get_blk(struct unit_test_state *uts, struct udevice **blkp)
{
	struct udevice *dev, *scsi;

	ut_assertok(start_ufs(uts, &dev));
	ut_assertok(device_find_first_child_by_uclass(dev, UCLASS_SCSI,
						      &scsi));
	ut_assertok(scsi_scan_dev(scsi, false));
	ut_assertok(device_find_first_child_by_uclass(scsi, UCLASS_BLK,
						      blkp));

	return 0;
}

/* Test that the driver brings the emulated controller up */
static int dm_test_ufs_probe(struct unit_test_state *uts)
{
	struct udevice *dev, *scsi;

	ut_assertok(start_ufs(uts, &dev));
	ut_asserteq_str("sandbox_ufs", dev->driver->name);

	/* the uclass adds the SCSI device the logical units sit behind */
	ut_assertok(device_find_first_child_by_uclass(dev, UCLASS_SCSI,
						      &scsi));
	ut_asserteq_str("ufs_scsi", scsi->driver->name);

	return 0;
}
DM_TEST(dm_test_ufs_probe, UTF_SCAN_FDT);

/* Test that a scan finds the one logical unit, once, with its details */
static int dm_test_ufs_scan(struct unit_test_state *uts)
{
	struct udevice *blk, *scsi, *child;
	struct blk_desc *desc;
	int count;

	ut_assertok(get_blk(uts, &blk));
	desc = dev_get_uclass_plat(blk);

	ut_asserteq(UFS_TEST_BLOCK_SIZE, desc->blksz);
	ut_asserteq(UFS_TEST_BLOCKS, desc->lba);
	ut_asserteq_str("SANDBOX", desc->vendor);
	ut_asserteq_str("UFS DISK", desc->product);
	ut_asserteq(0, desc->target);
	ut_asserteq(0, desc->lun);

	/*
	 * A UFS device is a single target, so no other block device turns up;
	 * the SCSI device's other child is the bootdev for this one
	 */
	scsi = dev_get_parent(blk);
	count = 0;
	device_foreach_child(child, scsi)
		count += device_get_uclass_id(child) == UCLASS_BLK;
	ut_asserteq(1, count);

	return 0;
}
DM_TEST(dm_test_ufs_scan, UTF_SCAN_FDT);

/* Test that a block written through the driver reads back */
static int dm_test_ufs_rw(struct unit_test_state *uts)
{
	u8 out[UFS_TEST_BLOCK_SIZE * 2], in[UFS_TEST_BLOCK_SIZE * 2];
	struct udevice *blk;
	int i;

	ut_assertok(get_blk(uts, &blk));

	for (i = 0; i < sizeof(out); i++)
		out[i] = i;
	ut_asserteq(2, blk_write(blk, 2, 2, out));

	memset(in, '\0', sizeof(in));
	ut_asserteq(2, blk_read(blk, 2, 2, in));
	ut_asserteq_mem(out, in, sizeof(out));

	/* the blocks on either side are untouched by that write */
	ut_asserteq(1, blk_read(blk, 1, 1, in));
	ut_asserteq(1, blk_read(blk, 4, 1, in + UFS_TEST_BLOCK_SIZE));
	for (i = 0; i < sizeof(in); i++)
		ut_asserteq(0, in[i]);

	return 0;
}
DM_TEST(dm_test_ufs_rw, UTF_SCAN_FDT);

/* Test that the device refuses a transfer past the end of the unit */
static int dm_test_ufs_range(struct unit_test_state *uts)
{
	u8 buf[UFS_TEST_BLOCK_SIZE];
	struct udevice *blk;

	ut_assertok(get_blk(uts, &blk));

	/* the last block is there, the one after it is not */
	ut_asserteq(1, blk_read(blk, UFS_TEST_BLOCKS - 1, 1, buf));
	ut_asserteq(-EIO, blk_read(blk, UFS_TEST_BLOCKS, 1, buf));

	return 0;
}
DM_TEST(dm_test_ufs_range, UTF_SCAN_FDT);
