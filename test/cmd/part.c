// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for part command
 *
 * Copyright (C) 2026 Amarula Solutions
 * Written by Dario Binacchi <dario.binacchi@amarulasolutions.com>
 */

#include <blkmap.h>
#include <command.h>
#include <dm.h>
#include <env.h>
#include <errno.h>
#include <malloc.h>
#include <part.h>
#include <vsprintf.h>
#include <dm/test.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>

/* Block size of a blkmap device */
#define BLKSZ		512

/* Blocks in the device the tests create, enough for the GPT and two partitions */
#define BLOCKS		0x800

/* Where the two partitions sit in the device, in bytes */
#define PART1_START	0x40000
#define PART1_SIZE	0x40000
#define PART2_START	0x80000
#define PART2_SIZE	0x40000

/* Partition UUIDs, which 'part uuid' and 'part number' look up */
#define PART1_UUID	"24156b69-3378-497f-bb3e-b982223de528"
#define PART2_UUID	"5272ee44-29ab-4d46-af6c-4b45ac67d3b7"

/* Type GUID which 'gpt write' gives a partition with no type of its own */
#define DATA_GUID	"ebd0a0a2-b9e5-4433-87c0-68b6b72699c7"

static struct disk_partition gpt_parts[] = {
	{
		.start = 48,
		.size = 1,
		.name = "test1",
		.uuid = "c5bce7a2-03f0-4d03-9048-01ff23b9d527",
	},
	{
		.start = 49,
		.size = 2,
		.name = "test2",
		.uuid = "9df346e8-2c53-4cd8-b9ac-3af83f9a9b74",
	},
};

static char disk_guid[UUID_STR_LEN + 1] =
	"8d60b397-1bb6-4d33-80ee-b1587d24c2f8";

static int setup_gpt_partitions(struct unit_test_state *uts,
				unsigned int mmc_dev_num)
{
	struct blk_desc *mmc_dev_desc;
	char dev_str[10];
	int i, ret;

	if (!IS_ENABLED(CONFIG_MMC))
		return -EAGAIN;

	snprintf(dev_str, sizeof(dev_str), "%u", mmc_dev_num);

	ret = blk_get_device_by_str("mmc", dev_str, &mmc_dev_desc);
	if (ret == -ENODEV)
		return -EAGAIN;

	ut_assert(ret >= 0 && ret == mmc_dev_num);

	if (IS_ENABLED(CONFIG_RANDOM_UUID)) {
		for (i = 0; i < ARRAY_SIZE(gpt_parts); i++)
			gen_rand_uuid_str(gpt_parts[i].uuid,
					  UUID_STR_FORMAT_STD);

		gen_rand_uuid_str(disk_guid, UUID_STR_FORMAT_STD);
	}

	ut_assertok(gpt_restore(mmc_dev_desc, disk_guid, gpt_parts,
				ARRAY_SIZE(gpt_parts)));
	return 0;
}

static int cmd_test_part_number(struct unit_test_state *uts)
{
	unsigned int mmc_dev_num = 2;
	char expected[10];
	int i, ret;

	ret = setup_gpt_partitions(uts, mmc_dev_num);
	if (ret == -EAGAIN)
		return ret;

	ut_assertok(ret);

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partnum", NULL);
		ut_assertok(run_commandf("part number mmc %u %s partnum",
					 mmc_dev_num, gpt_parts[i].name));
		snprintf(expected, sizeof(expected), "0x%x", i + 1);
		ut_asserteq_str(expected, env_get("partnum"));
	}

	env_set("partnum", NULL);
	ut_asserteq(1, run_commandf("part number mmc %u bogus partnum",
				    mmc_dev_num));
	ut_assertnull(env_get("partnum"));

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partnum", NULL);
		ut_assertok(run_commandf("part number mmc %u %s partnum",
					 mmc_dev_num, gpt_parts[i].uuid));
		snprintf(expected, sizeof(expected), "0x%x", i + 1);
		ut_asserteq_str(expected, env_get("partnum"));
	}

	env_set("partnum", NULL);
	ut_asserteq(1, run_commandf("part number mmc %u %s partnum",
				    mmc_dev_num,
				    "00000000-0000-0000-0000-000000000000"));
	ut_assertnull(env_get("partnum"));

	return 0;
}
CMD_TEST(cmd_test_part_number, UTF_CONSOLE);

static int cmd_test_part_start(struct unit_test_state *uts)
{
	unsigned int mmc_dev_num = 2;
	char expected[32];
	int i, ret;

	ret = setup_gpt_partitions(uts, mmc_dev_num);
	if (ret == -EAGAIN)
		return ret;

	ut_assertok(ret);

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partstart", NULL);
		ut_assertok(run_commandf("part start mmc %u %d partstart",
					 mmc_dev_num, i + 1));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].start);
		ut_asserteq_str(expected, env_get("partstart"));
	}

	env_set("partstart", NULL);
	ut_asserteq(1, run_commandf("part start mmc %u 3 partstart",
				    mmc_dev_num));
	ut_assertnull(env_get("partstart"));

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partstart", NULL);
		ut_assertok(run_commandf("part start mmc %u %s partstart",
					 mmc_dev_num, gpt_parts[i].name));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].start);
		ut_asserteq_str(expected, env_get("partstart"));
	}

	env_set("partstart", NULL);
	ut_asserteq(1, run_commandf("part start mmc %u bogus partstart",
				    mmc_dev_num));
	ut_assertnull(env_get("partstart"));

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partstart", NULL);
		ut_assertok(run_commandf("part start mmc %u %s partstart",
					 mmc_dev_num, gpt_parts[i].uuid));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].start);
		ut_asserteq_str(expected, env_get("partstart"));
	}

	env_set("partstart", NULL);
	ut_asserteq(1, run_commandf("part start mmc %u %s partstart",
				    mmc_dev_num,
				    "00000000-0000-0000-0000-000000000000"));
	ut_assertnull(env_get("partstart"));

	return 0;
}
CMD_TEST(cmd_test_part_start, UTF_CONSOLE);

static int cmd_test_part_size(struct unit_test_state *uts)
{
	unsigned int mmc_dev_num = 2;
	char expected[32];
	int i, ret;

	ret = setup_gpt_partitions(uts, mmc_dev_num);
	if (ret == -EAGAIN)
		return ret;

	ut_assertok(ret);

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partsize", NULL);
		ut_assertok(run_commandf("part size mmc %u %d partsize",
					 mmc_dev_num, i + 1));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].size);
		ut_asserteq_str(expected, env_get("partsize"));
	}

	env_set("partsize", NULL);
	ut_asserteq(1, run_commandf("part size mmc %u 3 partsize",
				    mmc_dev_num));
	ut_assertnull(env_get("partsize"));

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partsize", NULL);
		ut_assertok(run_commandf("part size mmc %u %s partsize",
					 mmc_dev_num, gpt_parts[i].name));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].size);
		ut_asserteq_str(expected, env_get("partsize"));
	}

	env_set("partsize", NULL);
	ut_asserteq(1, run_commandf("part size mmc %u bogus partsize",
				    mmc_dev_num));
	ut_assertnull(env_get("partsize"));

	for (i = 0; i < ARRAY_SIZE(gpt_parts); i++) {
		env_set("partsize", NULL);
		ut_assertok(run_commandf("part size mmc %u %s partsize",
					 mmc_dev_num, gpt_parts[i].uuid));
		snprintf(expected, sizeof(expected), "%lx",
			 (unsigned long)gpt_parts[i].size);
		ut_asserteq_str(expected, env_get("partsize"));
	}

	env_set("partsize", NULL);
	ut_asserteq(1, run_commandf("part size mmc %u %s partsize",
				    mmc_dev_num,
				    "00000000-0000-0000-0000-000000000000"));
	ut_assertnull(env_get("partsize"));

	return 0;
}
CMD_TEST(cmd_test_part_size, UTF_CONSOLE);

/* Last line of the long help, which the dupcheck sub-command adds to */
#define LAST_HELP_LINE	"    - list supported partition table types"
#define DUPCHECK_HELP_LINE \
	"    - scan all block devices for duplicate partition UUIDs and labels"

/* Command which writes the partition table the tests below work on */
#define GPT_WRITE_CMD \
	"gpt write blkmap %d 'name=%s,start=%#x,size=%#x,uuid=%s;name=%s,start=%#x,size=%#x,uuid=%s'"

/**
 * struct part_dev - A memory-backed block device holding a partition table
 *
 * @dev: blkmap device
 * @mem: Memory holding the contents of the device
 * @seq: Device number, which is what the command takes as its <dev> argument
 */
struct part_dev {
	struct udevice *dev;
	void *mem;
	int seq;
};

/**
 * have_tools() - Check for the commands the tests need to make a partition
 *
 * Nothing else here can write a partition table, so the tests use 'gpt write'
 * on a device built out of memory with blkmap.
 *
 * Return: true if such a device can be made
 */
static bool have_tools(void)
{
	return IS_ENABLED(CONFIG_CMD_BLKMAP) && IS_ENABLED(CONFIG_CMD_GPT) &&
		IS_ENABLED(CONFIG_EFI_PARTITION) &&
		IS_ENABLED(CONFIG_PARTITION_UUIDS);
}

/**
 * make_dev() - Create a block device holding two named partitions
 *
 * @uts: Test state
 * @pd: Device to fill in
 * @label: Name for the blkmap device
 * @name1: Name of the first partition
 * @uuid1: Partition UUID of the first partition
 * @name2: Name of the second partition
 * @uuid2: Partition UUID of the second partition
 * Return: 0 if OK, other value on error
 */
static int make_dev(struct unit_test_state *uts, struct part_dev *pd,
		    const char *label, const char *name1, const char *uuid1,
		    const char *name2, const char *uuid2)
{
	pd->mem = calloc(1, BLOCKS * BLKSZ);
	ut_assertnonnull(pd->mem);

	ut_assertok(blkmap_create(label, &pd->dev));
	ut_assertok(blkmap_map_mem(pd->dev, 0, BLOCKS, pd->mem));
	pd->seq = dev_seq(pd->dev);

	ut_assertok(run_commandf(GPT_WRITE_CMD, pd->seq, name1, PART1_START,
				 PART1_SIZE, uuid1, name2, PART2_START,
				 PART2_SIZE, uuid2));
	ut_assert_nextline("Writing GPT: success!");
	ut_assert_console_end();

	return 0;
}

/**
 * free_dev() - Drop a device made by make_dev()
 *
 * @uts: Test state
 * @pd: Device to drop
 * Return: 0 if OK, other value on error
 */
static int free_dev(struct unit_test_state *uts, struct part_dev *pd)
{
	ut_assertok(blkmap_destroy(pd->dev));
	free(pd->mem);

	return 0;
}

/**
 * check_partition_table() - Check the table which 'part list' prints
 *
 * @uts: Test state
 * @pd: Device the table was read from
 * Return: 0 if OK, other value on error
 */
static int check_partition_table(struct unit_test_state *uts,
				 struct part_dev *pd)
{
	ut_assert_nextline_empty();
	ut_assert_nextline("Partition Map for blkmap device %d  --   Partition Type: EFI",
			   pd->seq);
	ut_assert_nextline_empty();
	ut_assert_nextline("Part\tStart LBA\tEnd LBA\t\tName");
	ut_assert_nextline("\tAttributes");
	ut_assert_nextline("\tType GUID");
	ut_assert_nextline("\tPartition GUID");
	ut_assert_nextline("  1\t0x%08x\t0x%08x\t\"first\"", PART1_START / BLKSZ,
			   (PART1_START + PART1_SIZE) / BLKSZ - 1);
	ut_assert_nextline("\tattrs:\t0x0000000000000000");
	ut_assert_nextline("\ttype:\t" DATA_GUID);
	ut_assert_nextline("\t\t(data)");
	ut_assert_nextline("\tguid:\t" PART1_UUID);
	ut_assert_nextline("  2\t0x%08x\t0x%08x\t\"second\"",
			   PART2_START / BLKSZ,
			   (PART2_START + PART2_SIZE) / BLKSZ - 1);
	ut_assert_nextline("\tattrs:\t0x0000000000000000");
	ut_assert_nextline("\ttype:\t" DATA_GUID);
	ut_assert_nextline("\t\t(data)");
	ut_assert_nextline("\tguid:\t" PART2_UUID);
	ut_assert_console_end();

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
	ut_assert_nextline("part - disk partition related commands");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("part uuid <interface> <dev>:<part>");
		if (IS_ENABLED(CONFIG_CMD_PART_DUPCHECK))
			ut_assert_skip_to_line(DUPCHECK_HELP_LINE);
		else
			ut_assert_skip_to_line(LAST_HELP_LINE);
	}
	ut_assert_console_end();

	return 0;
}

/* Test printing a partition table and looking up a single partition */
static int cmd_test_part_base(struct unit_test_state *uts)
{
	struct part_dev pd;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &pd, "part", "first", PART1_UUID, "second",
			     PART2_UUID));

	ut_assertok(run_commandf("part list blkmap %d", pd.seq));
	ut_assertok(check_partition_table(uts, &pd));

	/* the UUID and the name of a partition, printed and in a variable */
	ut_assertok(run_commandf("part uuid blkmap %d:2", pd.seq));
	ut_assert_nextline(PART2_UUID);
	ut_assertok(run_commandf("part uuid blkmap %d:2 part_uuid", pd.seq));
	ut_asserteq_str(PART2_UUID, env_get("part_uuid"));

	ut_assertok(run_commandf("part name blkmap %d 1 part_name", pd.seq));
	ut_asserteq_str("first", env_get("part_name"));
	ut_assert_console_end();

	/* the type GUID, which is the one 'gpt write' gives a data partition */
	if (IS_ENABLED(CONFIG_PARTITION_TYPE_GUID)) {
		ut_assertok(run_commandf("part type blkmap %d:1", pd.seq));
		ut_assert_nextline(DATA_GUID);
		ut_assertok(run_commandf("part type blkmap %d:1 part_type",
					 pd.seq));
		ut_asserteq_str(DATA_GUID, env_get("part_type"));
		ut_assert_console_end();
	}

	/* the partition-table types this board knows about */
	ut_assertok(run_command("part types", 0));
	ut_assert_nextlinen("Supported partition tables: ");
	ut_assert_console_end();

	ut_assertok(env_set("part_uuid", NULL));
	ut_assertok(env_set("part_name", NULL));
	ut_assertok(env_set("part_type", NULL));
	ut_assertok(free_dev(uts, &pd));

	return 0;
}
CMD_TEST(cmd_test_part_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the list of partition numbers which 'part list' can store */
static int cmd_test_part_list(struct unit_test_state *uts)
{
	struct part_dev pd;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &pd, "part", "first", PART1_UUID, "second",
			     PART2_UUID));

	ut_assertok(run_commandf("part list blkmap %d part_nums", pd.seq));
	ut_asserteq_str("1 2", env_get("part_nums"));
	ut_assert_console_end();

	/*
	 * Neither partition is bootable, so the list is empty, which deletes
	 * the variable rather than leaving it set to an empty string
	 */
	ut_assertok(run_commandf("part list blkmap %d -bootable part_nums",
				 pd.seq));
	ut_assertnull(env_get("part_nums"));
	ut_assert_console_end();

	/* an option the sub-command does not have */
	ut_asserteq(1, run_commandf("part list blkmap %d -nosuch part_nums",
				    pd.seq));
	ut_assert_nextline("Unknown option -nosuch");
	ut_assertok(check_usage(uts));

	/* a variable with anything after it */
	ut_asserteq(1, run_commandf("part list blkmap %d part_nums extra",
				    pd.seq));
	ut_assertok(check_usage(uts));

	ut_assertok(env_set("part_nums", NULL));
	ut_assertok(free_dev(uts, &pd));

	return 0;
}
CMD_TEST(cmd_test_part_list, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test reading the partition table with a different driver */
static int cmd_test_part_set(struct unit_test_state *uts)
{
	struct part_dev pd;

	if (!have_tools())
		return -EAGAIN;
	ut_assertok(make_dev(uts, &pd, "part", "first", PART1_UUID, "second",
			     PART2_UUID));

	/*
	 * The protective MBR which 'gpt write' leaves at the front of the
	 * device becomes the whole of the table when it is read as DOS
	 */
	if (IS_ENABLED(CONFIG_DOS_PARTITION)) {
		ut_assertok(run_commandf("part set blkmap %d dos", pd.seq));
		ut_assert_nextline_empty();
		ut_assert_nextline("Partition Map for blkmap device %d  --   Partition Type: DOS",
				   pd.seq);
		ut_assert_nextline_empty();
		ut_assert_nextline("Part\tStart Sector\tNum Sectors\tUUID\t\tType");
		ut_assert_nextline("  1\t1         \t%-10d\t00000000-01\tee",
				   BLOCKS - 1);
		ut_assert_console_end();
	}

	/* going back to EFI gives the table the test wrote */
	ut_assertok(run_commandf("part set blkmap %d efi", pd.seq));
	ut_assertok(check_partition_table(uts, &pd));

	/* a type no driver provides, and a device which does not exist */
	ut_asserteq(1, run_commandf("part set blkmap %d nosuch", pd.seq));
	ut_assert_nextline("Unknown partition type 'nosuch'");
	ut_assert_console_end();

	ut_asserteq(1, run_command("part set blkmap 99 efi", 0));
	ut_assert_nextline("** Bad device specification blkmap 99 **");
	ut_assert_console_end();

	ut_assertok(free_dev(uts, &pd));

	return 0;
}
CMD_TEST(cmd_test_part_set, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the warning which a partition UUID found on two devices produces */
static int cmd_test_part_dupcheck(struct unit_test_state *uts)
{
	struct part_dev pd1, pd2;

	if (!have_tools() || !IS_ENABLED(CONFIG_CMD_PART_DUPCHECK))
		return -EAGAIN;

	/* the same UUID on two devices, with every name different */
	ut_assertok(make_dev(uts, &pd1, "dup1", "one", PART1_UUID, "two",
			     PART2_UUID));
	ut_assertok(make_dev(uts, &pd2, "dup2", "three", PART1_UUID, "four",
			     "00000000-0000-4000-8000-000000000001"));

	ut_asserteq(1, run_command("part dupcheck", 0));
	ut_assert_skip_to_line("Warning: duplicate PARTUUID " PART1_UUID
			       " (2 copies)");
	ut_assert_nextlinen("  found on ");
	ut_assert_nextlinen("  found on ");
	ut_assert_nextlinen("Found 1 duplicate PARTUUID(s) (2 total copies) among ");
	ut_assert_nextlinen("No duplicate PARTLABELs found (");
	ut_assert_console_end();

	ut_assertok(free_dev(uts, &pd2));
	ut_assertok(free_dev(uts, &pd1));

	return 0;
}
CMD_TEST(cmd_test_part_dupcheck, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that the command refuses a sub-command it does not have */
static int cmd_test_part_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("part", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("part frobnicate", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("part uuid", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("part list", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("part start mmc 0", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("part set mmc 0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_part_usage, UTF_CONSOLE);
