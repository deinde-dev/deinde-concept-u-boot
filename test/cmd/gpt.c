// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the gpt command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blkmap.h>
#include <command.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <malloc.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Block size of a blkmap device */
#define BLKSZ		512

/* Blocks in the device the tests create, enough for two partitions */
#define BLOCKS		0x400

/* UUIDs the layout asks for, so that the table does not change run to run */
#define DISK_UUID	"2e5f4e2a-0000-4000-8000-000000000000"
#define PART1_UUID	"2e5f4e2a-0000-4000-8000-000000000001"
#define PART2_UUID	"2e5f4e2a-0000-4000-8000-000000000002"

/* Type GUID the command uses where the layout gives none */
#define DATA_GUID	"ebd0a0a2-b9e5-4433-87c0-68b6b72699c7"

/*
 * Layout the tests write: 'part1', then a bootable 'part2' after it. The
 * quotes are part of it, since the parser treats the ';' between the
 * descriptors as the end of the command otherwise.
 */
#define PARTS \
	"'uuid_disk=" DISK_UUID \
	";name=part1,start=0x10000,size=0x20000,uuid=" PART1_UUID \
	";name=part2,size=0x40000,bootable,uuid=" PART2_UUID "'"

/*
 * Every test here carries UTF_DM, as the blkmap tests do, since the device it
 * creates must be bound in the devicetree the test is running against
 */

/**
 * struct gpt_dev - A memory-backed block device holding a partition table
 *
 * @dev: blkmap device
 * @mem: Memory holding the contents of the device
 * @seq: Device number, which is what the command takes as its <dev> argument
 */
struct gpt_dev {
	struct udevice *dev;
	void *mem;
	int seq;
};

/**
 * have_tools() - Check for the options the tests need
 *
 * The table goes into a memory-backed blkmap device, so that nothing outside
 * the test can see it, and the layout names a UUID for each partition.
 *
 * Return: true if a device with a GPT can be made
 */
static bool have_tools(void)
{
	return IS_ENABLED(CONFIG_CMD_BLKMAP) &&
		IS_ENABLED(CONFIG_EFI_PARTITION) &&
		IS_ENABLED(CONFIG_PARTITION_UUIDS);
}

/**
 * make_dev() - Create a block device with no partition table on it
 *
 * @uts: Test state
 * @gdev: Device to fill in
 * Return: 0 if OK, other value on error
 */
static int make_dev(struct unit_test_state *uts, struct gpt_dev *gdev)
{
	gdev->mem = calloc(1, BLOCKS * BLKSZ);
	ut_assertnonnull(gdev->mem);

	ut_assertok(blkmap_create("gpt", &gdev->dev));
	ut_assertok(blkmap_map_mem(gdev->dev, 0, BLOCKS, gdev->mem));
	gdev->seq = dev_seq(gdev->dev);

	return 0;
}

/**
 * free_dev() - Drop a device made by make_dev()
 *
 * @uts: Test state
 * @gdev: Device to drop
 * Return: 0 if OK, other value on error
 */
static int free_dev(struct unit_test_state *uts, struct gpt_dev *gdev)
{
	ut_assertok(blkmap_destroy(gdev->dev));
	free(gdev->mem);

	return 0;
}

/**
 * write_parts() - Write the test layout to a device
 *
 * @uts: Test state
 * @gdev: Device to write to
 * Return: 0 if OK, other value on error
 */
static int write_parts(struct unit_test_state *uts, struct gpt_dev *gdev)
{
	ut_assertok(run_commandf("gpt write blkmap %d %s", gdev->seq, PARTS));
	ut_assert_nextline("Writing GPT: success!");
	ut_assert_console_end();

	return 0;
}

/**
 * check_part() - Check the lines 'gpt read' shows for one partition
 *
 * The start and the size are rounded down to a whole megabyte, so both read
 * as 0MiB for a device of this size.
 *
 * @uts: Test state
 * @num: Partition number, counting from 1
 * @name: Expected partition name
 * @bootable: Expected value of the bootable flag
 * @uuid: Expected partition UUID
 * Return: 0 if OK, other value on error
 */
static int check_part(struct unit_test_state *uts, int num, const char *name,
		      int bootable, const char *uuid)
{
	ut_assert_nextline("Partition %d:", num);
	ut_assert_nextline("Start 0MiB, size 0MiB");
	ut_assert_nextline("Block size %d, name %s", BLKSZ, name);
	ut_assert_nextline("Type data, bootable %d", bootable);
	if (IS_ENABLED(CONFIG_PARTITION_UUIDS))
		ut_assert_nextline("UUID %s", uuid);
	if (IS_ENABLED(CONFIG_PARTITION_TYPE_GUID))
		ut_assert_nextline("Type GUID %s", DATA_GUID);
	ut_assert_nextline_empty();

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
	ut_assert_nextline("gpt - GUID Partition Table");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		if (IS_ENABLED(CONFIG_CMD_GPT_RENAME))
			ut_assert_skip_to_line(" gpt transpose mmc 0 1 2");
		else
			ut_assert_skip_to_line(" gpt guid mmc 0 varname");
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}

/* Test writing a table, checking it and repairing it */
static int cmd_test_gpt_base(struct unit_test_state *uts)
{
	struct gpt_dev gdev;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &gdev));

	/* an empty device has no table to check against */
	ut_asserteq(1, run_commandf("gpt verify blkmap %d %s", gdev.seq,
				    PARTS));
	ut_assert_nextline("Verify GPT: error!");
	ut_assert_console_end();

	ut_assertok(write_parts(uts, &gdev));

	ut_assertok(run_commandf("gpt verify blkmap %d %s", gdev.seq, PARTS));
	ut_assert_nextline("Verify GPT: success!");
	ut_assert_console_end();

	ut_assertok(run_commandf("gpt guid blkmap %d", gdev.seq));
	ut_assert_nextline(DISK_UUID);
	ut_assert_nextline("success!");
	ut_assert_console_end();

	ut_assertok(run_commandf("gpt repair blkmap %d", gdev.seq));
	ut_assert_nextline("Repairing GPT: success!");
	ut_assert_console_end();

	ut_assertok(free_dev(uts, &gdev));

	return 0;
}
CMD_TEST(cmd_test_gpt_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);

/* Test the variables the command sets */
static int cmd_test_gpt_env(struct unit_test_state *uts)
{
	struct gpt_dev gdev;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &gdev));
	ut_assertok(write_parts(uts, &gdev));

	/* the information about one partition */
	ut_assertok(run_commandf("gpt setenv blkmap %d part2", gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	ut_asserteq_str("180", env_get("gpt_partition_addr"));
	ut_asserteq_str("200", env_get("gpt_partition_size"));
	ut_asserteq_str("part2", env_get("gpt_partition_name"));
	ut_asserteq_str("2", env_get("gpt_partition_entry"));
	ut_asserteq_str("1", env_get("gpt_partition_bootable"));

	/* the names of every partition */
	ut_assertok(run_commandf("gpt enumerate blkmap %d", gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	ut_asserteq_str("part1 part2", env_get("gpt_partition_list"));

	/* the disk GUID */
	ut_assertok(run_commandf("gpt guid blkmap %d gpt_test_guid",
				 gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	ut_asserteq_str(DISK_UUID, env_get("gpt_test_guid"));

	/* leave the environment as it was found */
	ut_assertok(env_set("gpt_partition_addr", NULL));
	ut_assertok(env_set("gpt_partition_size", NULL));
	ut_assertok(env_set("gpt_partition_name", NULL));
	ut_assertok(env_set("gpt_partition_entry", NULL));
	ut_assertok(env_set("gpt_partition_bootable", NULL));
	ut_assertok(env_set("gpt_partition_list", NULL));
	ut_assertok(env_set("gpt_test_guid", NULL));

	ut_assertok(free_dev(uts, &gdev));

	return 0;
}
CMD_TEST(cmd_test_gpt_env, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);

/* Test reading the table, as a listing and as a layout string */
static int cmd_test_gpt_read(struct unit_test_state *uts)
{
	/* the type GUID is part of the layout string only with this option */
	const char *type = IS_ENABLED(CONFIG_PARTITION_TYPE_GUID) ?
		",type=" DATA_GUID : "";
	char expect[512];
	struct gpt_dev gdev;
	int len;

	if (!have_tools() || !IS_ENABLED(CONFIG_CMD_GPT_RENAME))
		return -EAGAIN;
	ut_assertok(make_dev(uts, &gdev));
	ut_assertok(write_parts(uts, &gdev));

	ut_assertok(run_commandf("gpt read blkmap %d", gdev.seq));
	ut_assertok(check_part(uts, 1, "part1", 0, PART1_UUID));
	ut_assertok(check_part(uts, 2, "part2", 1, PART2_UUID));
	ut_assert_nextline("success!");
	ut_assert_console_end();

	/* the string form is what 'gpt write' takes back */
	ut_assertok(run_commandf("gpt read blkmap %d gpt_test_parts",
				 gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	len = snprintf(expect, sizeof(expect),
		       "uuid_disk=%s;name=part1,start=0x10000,size=0x20000%s,uuid=%s;",
		       DISK_UUID, type, PART1_UUID);
	snprintf(expect + len, sizeof(expect) - len,
		 "name=part2,start=0x30000,size=0x40000%s,uuid=%s,bootable;",
		 type, PART2_UUID);
	ut_asserteq_str(expect, env_get("gpt_test_parts"));

	ut_assertok(env_set("gpt_test_parts", NULL));

	ut_assertok(free_dev(uts, &gdev));

	return 0;
}
CMD_TEST(cmd_test_gpt_read, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);

/* Test changing the names and the order of the entries */
static int cmd_test_gpt_rename(struct unit_test_state *uts)
{
	struct gpt_dev gdev;

	if (!have_tools() || !IS_ENABLED(CONFIG_CMD_GPT_RENAME))
		return -EAGAIN;
	ut_assertok(make_dev(uts, &gdev));
	ut_assertok(write_parts(uts, &gdev));

	/* renaming the first entry shows the table it leaves behind */
	ut_assertok(run_commandf("gpt rename blkmap %d 1 first", gdev.seq));
	ut_assert_nextline("new partition table with 2 partitions is:");
	ut_assertok(check_part(uts, 1, "first", 0, PART1_UUID));
	ut_assertok(check_part(uts, 2, "part2", 1, PART2_UUID));
	ut_assert_nextline("success!");
	ut_assert_console_end();

	/* a swap exchanges the two names, leaving the entries where they are */
	ut_assertok(run_commandf("gpt swap blkmap %d first part2", gdev.seq));
	ut_assert_nextline("new partition table with 2 partitions is:");
	ut_assertok(check_part(uts, 1, "part2", 0, PART1_UUID));
	ut_assertok(check_part(uts, 2, "first", 1, PART2_UUID));
	ut_assert_nextline("success!");
	ut_assert_console_end();

	/* a transpose moves the entries themselves */
	ut_assertok(run_commandf("gpt transpose blkmap %d 1 2", gdev.seq));
	ut_assert_nextline("new partition table with 2 partitions is:");
	ut_assertok(check_part(uts, 1, "first", 1, PART2_UUID));
	ut_assertok(check_part(uts, 2, "part2", 0, PART1_UUID));
	ut_assert_nextline("success!");
	ut_assert_console_end();

	/* the bootable flag goes to the partitions in the list and no other */
	ut_assertok(run_commandf("gpt set-bootable blkmap %d part2",
				 gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();

	ut_assertok(run_commandf("gpt setenv blkmap %d first", gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	ut_asserteq_str("0", env_get("gpt_partition_bootable"));

	ut_assertok(run_commandf("gpt setenv blkmap %d part2", gdev.seq));
	ut_assert_nextline("success!");
	ut_assert_console_end();
	ut_asserteq_str("1", env_get("gpt_partition_bootable"));

	ut_assertok(env_set("gpt_partition_addr", NULL));
	ut_assertok(env_set("gpt_partition_size", NULL));
	ut_assertok(env_set("gpt_partition_name", NULL));
	ut_assertok(env_set("gpt_partition_entry", NULL));
	ut_assertok(env_set("gpt_partition_bootable", NULL));

	ut_assertok(free_dev(uts, &gdev));

	return 0;
}
CMD_TEST(cmd_test_gpt_rename, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);

/* Test the arguments the command refuses and the failures it reports */
static int cmd_test_gpt_errors(struct unit_test_state *uts)
{
	struct gpt_dev gdev;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &gdev));

	/* a sub-command, an interface and a device number are all needed */
	ut_asserteq(1, run_command("gpt", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("gpt write blkmap"));
	ut_assertok(check_usage(uts));

	/* 'write' needs a layout, and refuses more arguments than it takes */
	ut_asserteq(1, run_commandf("gpt write blkmap %d", gdev.seq));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("gpt write blkmap %d %s extra extra",
				    gdev.seq, PARTS));
	ut_assertok(check_usage(uts));

	/* only the sub-commands in the help text are known */
	ut_asserteq(1, run_commandf("gpt frobnicate blkmap %d", gdev.seq));
	ut_assertok(check_usage(uts));

	/* the command takes no options */
	ut_asserteq(1, run_commandf("gpt -x verify blkmap %d", gdev.seq));
	ut_assertok(check_usage(uts));

	/* the device number must be a number, and the device must exist */
	ut_asserteq(1, run_commandf("gpt write blkmap x"));
	ut_assert_nextline("'x' is not a number");
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("gpt write blkmap 99 %s", PARTS));
	ut_assert_nextline("do_gpt: blkmap dev 99 NOT available");
	ut_assert_console_end();

	/*
	 * A layout which does not match the device fails. The complaint about
	 * the partition comes from pr_err(), whose presence and prefix depend
	 * on the log settings, so skip to the result the command gives
	 */
	ut_assertok(write_parts(uts, &gdev));
	ut_asserteq(1, run_commandf(
		"gpt verify blkmap %d 'uuid_disk=%s;name=part1,start=0x10000,size=0x30000,uuid=%s'",
		gdev.seq, DISK_UUID, PART1_UUID));
	ut_assert_skip_to_line("Verify GPT: error!");
	ut_assert_console_end();

	ut_assertok(free_dev(uts, &gdev));

	return 0;
}
CMD_TEST(cmd_test_gpt_errors, UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA |
	 UTF_SCAN_FDT);
