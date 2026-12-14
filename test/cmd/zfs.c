// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the zfsls and zfsload commands
 *
 * The tests at the end are manual, since a real ZFS pool can only be made by
 * the host's own tools; the Python side makes one and passes its path in, see
 * test/py/tests/test_zfs.py
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blkmap.h>
#include <command.h>
#include <console.h>
#include <dm.h>
#include <env.h>
#include <malloc.h>
#include <mapmem.h>
#include <vsprintf.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <linux/sizes.h>

/* Block size of a blkmap device */
#define BLKSZ		512

/*
 * Size of the device the tests use. ZFS keeps two of its four vdev labels at
 * the start of a device and two at the end, each 256KB, so on a smaller
 * device the last two fall outside it and the reader complains about reads
 * past the end rather than about the labels
 */
#define DEV_BLOCKS	(SZ_2M / BLKSZ)

/* Address zfsload is asked to load to */
#define LOAD_ADDR	0x2000000

/* Number of vdev labels the reader tries before giving up */
#define LABELS		4

/* fs_image: path to the ZFS pool which the Python side makes */
#define ARG_IMAGE	0

/*
 * What test/py/tests/test_zfs.py puts in the pool: a boot directory in the
 * root dataset holding a kernel, a child dataset called ROOT with a kernel of
 * its own, and a snapshot of the root dataset called install
 */
#define ZIMAGE		"Hello, world!\n"
#define ZIMAGE_SIZE	14
#define VMLINUZ		"Kernel image\n"
#define VMLINUZ_SIZE	13

/* The '<DIR> ' or whitespace marker which zfs_print() puts before a name */
#define DIR_PREFIX	"<DIR>  "
#define FILE_PREFIX	"\t\t  "

/*
 * Nothing here can make a real ZFS pool: no host tool in the tree writes one
 * and the format is far too large to fill in by hand. So these tests cover
 * the command's own argument handling and the error paths, with a device
 * whose contents are not ZFS at all
 */

/**
 * struct zfs_dev - A memory-backed block device holding no ZFS pool
 *
 * @dev: blkmap device
 * @mem: Memory holding the contents of the device, all zeroes
 * @seq: Device number, which is what the commands take as their <dev>
 */
struct zfs_dev {
	struct udevice *dev;
	void *mem;
	int seq;
};

/**
 * make_dev() - Create a block device backed by a fresh piece of memory
 *
 * @uts: Test state
 * @zd: Device to fill in
 * @label: blkmap label, which must not be in use
 * Return: 0 if OK, other value on error
 */
static int make_dev(struct unit_test_state *uts, struct zfs_dev *zd,
		    const char *label)
{
	zd->mem = calloc(1, DEV_BLOCKS * BLKSZ);
	ut_assertnonnull(zd->mem);

	ut_assertok(blkmap_create(label, &zd->dev));
	ut_assertok(blkmap_map_mem(zd->dev, 0, DEV_BLOCKS, zd->mem));
	zd->seq = dev_seq(zd->dev);

	return 0;
}

/**
 * free_dev() - Drop a device made by make_dev()
 *
 * @uts: Test state
 * @zd: Device to drop
 * Return: 0 if OK, other value on error
 */
static int free_dev(struct unit_test_state *uts, struct zfs_dev *zd)
{
	ut_assertok(blkmap_destroy(zd->dev));
	free(zd->mem);

	return 0;
}

/**
 * check_no_pool() - Check the complaint about each label in turn
 *
 * The reader works through all four labels before it decides there is no
 * pool, so a device of zeroes produces the same three lines four times.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_no_pool(struct unit_test_state *uts)
{
	int label;

	for (label = 0; label < LABELS; label++) {
		ut_assert_nextline("zfs incorrect nvlist header");
		ut_assert_nextline("zfs pool state not found");
		ut_assert_nextline("zfs error checking label %d", label);
	}
	ut_assert_nextline("couldn't find a valid ZFS label");

	return 0;
}

/**
 * check_zfsls_usage() - Check the zfsls usage message
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_zfsls_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("zfsls - list files in a directory (default /)");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("zfsls <interface> <dev[:part]> [directory]");
	ut_assert_nextline(
		"\t  - list files from 'dev' on 'interface' in a '/DATASET/@/$dir/'");
	ut_assert_console_end();

	return 0;
}

/**
 * check_zfsload_usage() - Check the zfsload usage message
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_zfsload_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("zfsload - load binary file from a ZFS filesystem");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(
		"zfsload <interface> <dev[:part]> [addr] [filename] [bytes]");
	ut_assert_nextline(
		"\t  - load binary file '/DATASET/@/$dir/$file' from 'dev' on 'interface'");
	ut_assert_nextline("\t\t to address 'addr' from ZFS filesystem");
	ut_assert_console_end();

	return 0;
}

/**
 * take_var() - Set an environment variable, keeping its old value
 *
 * Other tests share these variables, so each one a test changes has to go
 * back as it was, deleted included.
 *
 * @uts: Test state
 * @name: Variable to set
 * @value: Value to set, or NULL to delete the variable
 * @prevp: Returns the old value, which the caller must free
 * Return: 0 if OK, other value on error
 */
static int take_var(struct unit_test_state *uts, const char *name,
		    const char *value, char **prevp)
{
	const char *prev = env_get(name);

	*prevp = NULL;
	if (prev) {
		*prevp = strdup(prev);
		ut_assertnonnull(*prevp);
	}
	ut_assertok(env_set(name, value));

	return 0;
}

/* Test listing a device which holds no ZFS pool */
static int cmd_test_zfsls_base(struct unit_test_state *uts)
{
	struct zfs_dev zd;
	char *prev;

	ut_assertok(make_dev(uts, &zd, "zfs-ls"));

	/* with no path the command looks for the datasets of the pool */
	ut_asserteq(1, run_commandf("zfsls blkmap %d", zd.seq));
	ut_assertok(check_no_pool(uts));
	ut_assert_console_end();

	/* a path naming a directory within a dataset gets no further */
	ut_asserteq(1, run_commandf("zfsls blkmap %d /@/boot", zd.seq));
	ut_assertok(check_no_pool(uts));
	ut_assert_console_end();

	/* nor does one naming a snapshot */
	ut_asserteq(1, run_commandf("zfsls blkmap %d /@install/boot", zd.seq));
	ut_assertok(check_no_pool(uts));
	ut_assert_console_end();

	/* with no device given, $bootdevice says which one to use */
	ut_assertok(take_var(uts, "bootdevice", simple_itoa(zd.seq), &prev));
	ut_asserteq(1, run_command("zfsls blkmap", 0));
	ut_assertok(check_no_pool(uts));
	ut_assert_console_end();

	ut_assertok(env_set("bootdevice", prev));
	free(prev);
	ut_assertok(free_dev(uts, &zd));

	return 0;
}
CMD_TEST(cmd_test_zfsls_base,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test the devices zfsls cannot find */
static int cmd_test_zfsls_nodev(struct unit_test_state *uts)
{
	char *prev;

	ut_asserteq(1, run_command("zfsls mmc 7", 0));
	ut_assert_nextline("** Bad device specification mmc 7 **");
	ut_assert_console_end();

	/* with neither a device nor $bootdevice there is nothing to look at */
	ut_assertok(take_var(uts, "bootdevice", NULL, &prev));
	ut_asserteq(1, run_command("zfsls mmc", 0));
	ut_assert_nextline("** No device specified **");
	ut_assert_console_end();

	/*
	 * A dash asks for $bootdevice as well, and reaches the same place.
	 * The command takes no options, yet the dash is not read as one:
	 * option parsing stops at the interface name in front of it
	 */
	ut_asserteq(1, run_command("zfsls mmc -", 0));
	ut_assert_nextline("** No device specified **");
	ut_assert_console_end();

	ut_assertok(env_set("bootdevice", prev));
	free(prev);

	return 0;
}
CMD_TEST(cmd_test_zfsls_nodev,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test the command lines zfsls refuses */
static int cmd_test_zfsls_usage(struct unit_test_state *uts)
{
	/* the interface is required */
	ut_asserteq(1, run_command("zfsls", 0));
	ut_assertok(check_zfsls_usage(uts));

	/* and one argument more than the command takes is refused */
	ut_asserteq(1, run_command("zfsls mmc 0 /@/ extra", 0));
	ut_assertok(check_zfsls_usage(uts));

	/* the command has no options, so any of them is refused */
	ut_asserteq(1, run_command("zfsls -x mmc 0", 0));
	ut_assertok(check_zfsls_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_zfsls_usage,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test loading from a device which holds no ZFS pool */
static int cmd_test_zfsload_base(struct unit_test_state *uts)
{
	struct zfs_dev zd;

	ut_assertok(make_dev(uts, &zd, "zfs-load"));

	ut_asserteq(1, run_commandf("zfsload blkmap %d %x /@/boot/zImage",
				    zd.seq, LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/zImage\" from blkmap device %d  ",
		zd.seq);
	ut_assertok(check_no_pool(uts));
	ut_assert_nextline("** File not found /@/boot/zImage **");
	ut_assert_console_end();

	/* a byte count makes no difference to a file which is not there */
	ut_asserteq(1, run_commandf("zfsload blkmap %d %x /@/boot/zImage 100",
				    zd.seq, LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/zImage\" from blkmap device %d  ",
		zd.seq);
	ut_assertok(check_no_pool(uts));
	ut_assert_nextline("** File not found /@/boot/zImage **");
	ut_assert_console_end();

	ut_assertok(free_dev(uts, &zd));

	return 0;
}
CMD_TEST(cmd_test_zfsload_base,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/*
 * Test the file name coming from $bootfile, which is the form taking three
 * arguments. The command used to read the address argument before working
 * out how many arguments it has, so this crashed sandbox
 */
static int cmd_test_zfsload_bootfile(struct unit_test_state *uts)
{
	struct zfs_dev zd;
	char *prev;

	ut_assertok(make_dev(uts, &zd, "zfs-bootfile"));
	ut_assertok(take_var(uts, "bootfile", "/@/vmlinuz", &prev));

	ut_asserteq(1, run_commandf("zfsload blkmap %d", zd.seq));
	ut_assert_nextline(
		"Loading file \"/@/vmlinuz\" from blkmap device %d  ", zd.seq);
	ut_assertok(check_no_pool(uts));
	ut_assert_nextline("** File not found /@/vmlinuz **");
	ut_assert_console_end();

	/* the address alone is the four-argument form, with the same name */
	ut_asserteq(1, run_commandf("zfsload blkmap %d %x", zd.seq, LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/vmlinuz\" from blkmap device %d  ", zd.seq);
	ut_assertok(check_no_pool(uts));
	ut_assert_nextline("** File not found /@/vmlinuz **");
	ut_assert_console_end();

	ut_assertok(env_set("bootfile", prev));
	free(prev);
	ut_assertok(free_dev(uts, &zd));

	return 0;
}
CMD_TEST(cmd_test_zfsload_bootfile,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test zfsload with no file name to be had from anywhere */
static int cmd_test_zfsload_nofile(struct unit_test_state *uts)
{
	char *prev;

	ut_assertok(take_var(uts, "bootfile", NULL, &prev));

	ut_asserteq(1, run_command("zfsload mmc 0", 0));
	ut_assert_nextline("** No boot file defined **");
	ut_assert_console_end();

	ut_assertok(env_set("bootfile", prev));
	free(prev);

	return 0;
}
CMD_TEST(cmd_test_zfsload_nofile,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/* Test the command lines zfsload refuses */
static int cmd_test_zfsload_usage(struct unit_test_state *uts)
{
	/* the interface and the device are both required */
	ut_asserteq(1, run_command("zfsload", 0));
	ut_assertok(check_zfsload_usage(uts));

	ut_asserteq(1, run_command("zfsload mmc", 0));
	ut_assertok(check_zfsload_usage(uts));

	/* and one argument more than the command takes is refused */
	ut_asserteq(1, run_command("zfsload mmc 0 1000 /@/x 10 extra", 0));
	ut_assertok(check_zfsload_usage(uts));

	/* the command has no options, so any of them is refused */
	ut_asserteq(1, run_command("zfsload -x mmc 0", 0));
	ut_assertok(check_zfsload_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_zfsload_usage,
	 UTF_CONSOLE | UTF_DM | UTF_SCAN_PDATA | UTF_SCAN_FDT);

/**
 * bind_pool() - Attach the pool which the Python side made
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int bind_pool(struct unit_test_state *uts)
{
	const char *fs_image = ut_str(ARG_IMAGE);

	ut_assertnonnull(fs_image);
	ut_assertok(run_commandf("host bind 0 %s", fs_image));
	console_record_reset();

	return 0;
}

/* Test that zfsls shows what a pool holds when given no dataset */
static int cmd_test_zfs_pool_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_pool(uts));

	/*
	 * A path with no '@' names a dataset, so this lists the dataset's own
	 * contents, then its children, then its snapshots. The pool's own
	 * $MOS, $FREE and $ORIGIN datasets are left out
	 */
	ut_assertok(run_command("zfsls host 0", 0));
	ut_assert_nextline(DIR_PREFIX "@");
	ut_assert_nextline(DIR_PREFIX "ROOT");
	ut_assert_nextline(DIR_PREFIX "@install");
	ut_assert_console_end();

	/* the root dataset is the default, so naming it changes nothing */
	ut_assertok(run_command("zfsls host 0 /", 0));
	ut_assert_nextline(DIR_PREFIX "@");
	ut_assert_nextline(DIR_PREFIX "ROOT");
	ut_assert_nextline(DIR_PREFIX "@install");
	ut_assert_console_end();

	/* the child dataset has neither children nor snapshots of its own */
	ut_assertok(run_command("zfsls host 0 /ROOT", 0));
	ut_assert_nextline(DIR_PREFIX "@");
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_pool_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that zfsls lists the files of a dataset */
static int cmd_test_zfs_dir_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_pool(uts));

	/* an '@' with nothing after it asks for the live contents */
	ut_assertok(run_command("zfsls host 0 /@/", 0));
	ut_assert_nextline(DIR_PREFIX "boot");
	ut_assert_console_end();

	ut_assertok(run_command("zfsls host 0 /@/boot", 0));
	ut_assert_nextline(FILE_PREFIX "zImage");
	ut_assert_console_end();

	/* a trailing slash makes no difference to a directory */
	ut_assertok(run_command("zfsls host 0 /@/boot/", 0));
	ut_assert_nextline(FILE_PREFIX "zImage");
	ut_assert_console_end();

	/* the child dataset is read in the same way */
	ut_assertok(run_command("zfsls host 0 /ROOT/@/", 0));
	ut_assert_nextline(FILE_PREFIX "vmlinuz");
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_dir_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that zfsls reads a snapshot as well as the live dataset */
static int cmd_test_zfs_snap_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_pool(uts));

	/* the snapshot was taken once the files were there */
	ut_assertok(run_command("zfsls host 0 /@install/boot", 0));
	ut_assert_nextline(FILE_PREFIX "zImage");
	ut_assert_console_end();

	/* the name can end the path, which lists the root of the snapshot */
	ut_assertok(run_command("zfsls host 0 /@install", 0));
	ut_assert_nextline(DIR_PREFIX "boot");
	ut_assert_console_end();

	/* a snapshot which is not there is reported by name */
	ut_asserteq(1, run_command("zfsls host 0 /@none/boot", 0));
	ut_assert_nextline("couldn't find 'none'");
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_snap_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test the paths zfsls cannot list, with a pool which can be read */
static int cmd_test_zfs_missing_norun(struct unit_test_state *uts)
{
	ut_assertok(bind_pool(uts));

	/* a name which the directory does not hold */
	ut_asserteq(1, run_command("zfsls host 0 /@/nodir", 0));
	ut_assert_nextline("couldn't find 'nodir'");
	ut_assert_console_end();

	/* a file is not a directory, so there is nothing to list */
	ut_asserteq(1, run_command("zfsls host 0 /@/boot/zImage", 0));
	ut_assert_nextline("not a directory");
	ut_assert_console_end();

	/* nor is a dataset which the pool does not hold */
	ut_asserteq(1, run_command("zfsls host 0 /nodata/@/", 0));
	ut_assert_nextline("couldn't find 'nodata'");
	ut_assert_console_end();

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_missing_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test that zfsload reads a file out of a pool */
static int cmd_test_zfs_load_norun(struct unit_test_state *uts)
{
	char *prev;

	ut_assertok(bind_pool(uts));
	ut_assertok(take_var(uts, "filesize", NULL, &prev));

	memset(map_sysmem(LOAD_ADDR, ZIMAGE_SIZE), 0, ZIMAGE_SIZE);
	ut_assertok(run_commandf("zfsload host 0 %x /@/boot/zImage", LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/zImage\" from host device 0  ");
	ut_assert_nextline("%d bytes read", ZIMAGE_SIZE);
	ut_assert_console_end();
	ut_asserteq_mem(ZIMAGE, map_sysmem(LOAD_ADDR, ZIMAGE_SIZE),
			ZIMAGE_SIZE);
	ut_asserteq(ZIMAGE_SIZE, env_get_hex("filesize", 0));

	/* the child dataset holds a file of its own */
	memset(map_sysmem(LOAD_ADDR, VMLINUZ_SIZE), 0, VMLINUZ_SIZE);
	ut_assertok(run_commandf("zfsload host 0 %x /ROOT/@/vmlinuz",
				 LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/ROOT/@/vmlinuz\" from host device 0  ");
	ut_assert_nextline("%d bytes read", VMLINUZ_SIZE);
	ut_assert_console_end();
	ut_asserteq_mem(VMLINUZ, map_sysmem(LOAD_ADDR, VMLINUZ_SIZE),
			VMLINUZ_SIZE);

	/* and so does the snapshot */
	memset(map_sysmem(LOAD_ADDR, ZIMAGE_SIZE), 0, ZIMAGE_SIZE);
	ut_assertok(run_commandf("zfsload host 0 %x /@install/boot/zImage",
				 LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@install/boot/zImage\" from host device 0  ");
	ut_assert_nextline("%d bytes read", ZIMAGE_SIZE);
	ut_assert_console_end();
	ut_asserteq_mem(ZIMAGE, map_sysmem(LOAD_ADDR, ZIMAGE_SIZE),
			ZIMAGE_SIZE);

	ut_assertok(env_set("filesize", prev));
	free(prev);

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_load_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test the byte count zfsload takes as its last argument */
static int cmd_test_zfs_load_count_norun(struct unit_test_state *uts)
{
	char *prev;

	ut_assertok(bind_pool(uts));
	ut_assertok(take_var(uts, "filesize", NULL, &prev));

	/* a count smaller than the file stops the read short */
	memset(map_sysmem(LOAD_ADDR, ZIMAGE_SIZE), 0, ZIMAGE_SIZE);
	ut_assertok(run_commandf("zfsload host 0 %x /@/boot/zImage 5",
				 LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/zImage\" from host device 0  ");
	ut_assert_nextline("5 bytes read");
	ut_assert_console_end();
	ut_asserteq_mem(ZIMAGE, map_sysmem(LOAD_ADDR, 5), 5);
	ut_asserteq(5, env_get_hex("filesize", 0));

	/* the rest of the file is left alone */
	ut_asserteq(0, *(char *)map_sysmem(LOAD_ADDR + 5, 1));

	/* a count larger than the file reads the whole of it */
	ut_assertok(run_commandf("zfsload host 0 %x /@/boot/zImage 100",
				 LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/zImage\" from host device 0  ");
	ut_assert_nextline("%d bytes read", ZIMAGE_SIZE);
	ut_assert_console_end();
	ut_asserteq(ZIMAGE_SIZE, env_get_hex("filesize", 0));

	ut_assertok(env_set("filesize", prev));
	free(prev);

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_load_count_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });

/* Test the files zfsload cannot read, with a pool which can be read */
static int cmd_test_zfs_load_missing_norun(struct unit_test_state *uts)
{
	char *prev;

	ut_assertok(bind_pool(uts));
	ut_assertok(take_var(uts, "filesize", "sentinel", &prev));

	/* a file which the directory does not hold */
	ut_asserteq(1, run_commandf("zfsload host 0 %x /@/boot/missing",
				    LOAD_ADDR));
	ut_assert_nextline(
		"Loading file \"/@/boot/missing\" from host device 0  ");
	ut_assert_nextline("couldn't find 'missing'");
	ut_assert_nextline("** File not found /@/boot/missing **");
	ut_assert_console_end();

	/* a directory is not a file, so it cannot be loaded */
	ut_asserteq(1, run_commandf("zfsload host 0 %x /@/boot", LOAD_ADDR));
	ut_assert_nextline("Loading file \"/@/boot\" from host device 0  ");
	ut_assert_nextline("not a file");
	ut_assert_nextline("** File not found /@/boot **");
	ut_assert_console_end();

	/* a path with no '@' in it names a dataset, so it names no file */
	ut_asserteq(1, run_commandf("zfsload host 0 %x /", LOAD_ADDR));
	ut_assert_nextline("Loading file \"/\" from host device 0  ");
	ut_assert_nextline("Missing @ or / separator");
	ut_assert_nextline("** File not found / **");
	ut_assert_console_end();

	/* a failed load leaves $filesize as it was */
	ut_asserteq_str("sentinel", env_get("filesize"));

	ut_assertok(env_set("filesize", prev));
	free(prev);

	return 0;
}
CMD_TEST_ARGS(cmd_test_zfs_load_missing_norun, UTF_CONSOLE | UTF_MANUAL,
	      { "fs_image", UT_ARG_STR });
