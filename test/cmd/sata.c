// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sata command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <command.h>
#include <console.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/ut.h>

/* number of blocks in the emulated drive, from its sandbox,blocks property */
#define SATA_BLOCKS	0x1000

/* a block well inside the drive */
#define SATA_BLOCK	0x100

/* how the emulated drive identifies itself */
#define SATA_DRIVE	"Model: SANDBOX SATA Firm: 1.0 Ser#: 0123456789"

/* the last line of the help text, which ends the usage message */
#define SATA_USAGE_LAST	"sata write addr blk# cnt"

/*
 * The lines a transfer prints, the block number being in decimal, so 256 for
 * SATA_BLOCK and 4096 for SATA_BLOCKS, just past the end of the drive. The
 * emulator refuses such a transfer outright, so -EINVAL appears in place of
 * the number of blocks moved.
 */
#define READ_OK \
	"sata read: device 0 block # 256, count 1 ... 1 blocks read: OK"
#define READ_ERR \
	"sata read: device 0 block # 4096, count 1 ... -22 blocks read: ERROR"
#define WRITE_OK \
	"sata write: device 0 block # 256, count 1 ... 1 blocks written: OK"
#define WRITE_ERR \
	"sata write: device 0 block # 4096, count 1 ... -22 blocks written: ERROR"

/**
 * start_sata() - Start the controller and check the emulated drive is there
 *
 * Each test gets a fresh driver-model state but the command's idea of the
 * current device is a static, so every test starts the controller again.
 *
 * @uts: Test state
 * Return: 0 if the drive is ready, 1 on failure
 */
static int start_sata(struct unit_test_state *uts)
{
	struct blk_desc *desc;

	ut_assertok(run_command("sata init", 0));
	ut_assert_console_end();

	desc = blk_get_devnum_by_uclass_id(UCLASS_AHCI, 0);
	ut_assertnonnull(desc);
	ut_asserteq(SATA_BLOCKS, desc->lba);

	return 0;
}

/**
 * check_usage() - Check the usage message, which a bad command line produces
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("sata - SATA sub system");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_line(SATA_USAGE_LAST);
	ut_assert_console_end();

	return 0;
}

/* Test the sub-commands which report on the drives */
static int cmd_test_sata_base(struct unit_test_state *uts)
{
	ut_assertok(start_sata(uts));

	/* the listing shows the drive the controller found */
	ut_assertok(run_command("sata info", 0));
	ut_assert_nextline("Device 0: " SATA_DRIVE);
	ut_assert_nextline("            Type: Hard Disk");
	ut_assert_nextline("            Capacity: 2.0 MB = 0.0 GB (4096 x 512)");
	ut_assert_console_end();

	/* the current device is that one, and says so by its own name */
	ut_assertok(run_command("sata device", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("sata device 0: " SATA_DRIVE);
	ut_assert_skip_to_linen("            Capacity:");
	ut_assert_console_end();

	/* selecting it reports the drive and then says that it is current */
	ut_assertok(run_command("sata device 0", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Device 0: " SATA_DRIVE);
	ut_assert_skip_to_line("... is now current device");
	ut_assert_console_end();

	/* the emulated drive has no partition table, which is not a failure */
	ut_assertok(run_command("sata part", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("no sata partition table available");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sata_base, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the sub-commands when the device asked for is not there */
static int cmd_test_sata_missing(struct unit_test_state *uts)
{
	ut_assertok(start_sata(uts));

	/*
	 * there is no second controller to start, so init falls back to the
	 * first one. This comes before the sub-commands below, which make a
	 * device current and so send init down its remove path instead.
	 */
	ut_assertok(run_command("sata init 99", 0));
	ut_assert_console_end();
	ut_assertnonnull(blk_get_devnum_by_uclass_id(UCLASS_AHCI, 0));

	/* there is one drive, so a high device number finds nothing */
	ut_asserteq(1, run_command("sata device 99", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Device 99: unknown device");
	ut_assert_console_end();

	ut_asserteq(1, run_command("sata part 99", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("sata device 99 not available");
	ut_assert_console_end();

	/* stop names the controller rather than falling back */
	ut_asserteq(1, run_command("sata stop 99", 0));
	ut_assert_nextline("Cannot find SATA device 99 (err=-19)");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sata_missing, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test reading blocks from the drive into memory */
static int cmd_test_sata_read(struct unit_test_state *uts)
{
	ulong addr = CONFIG_SYS_LOAD_ADDR + 0x3000;
	u8 *buf;

	ut_assertok(start_sata(uts));

	buf = map_sysmem(addr, 512);
	memset(buf, 0xff, 512);

	ut_assertok(run_commandf("sata read %lx %x 1", addr, SATA_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_OK);
	ut_assert_console_end();

	/* the drive starts out empty, so the memory is now clear */
	ut_asserteq(0, buf[0]);
	ut_asserteq(0, buf[511]);

	/* a read which runs off the end of the drive gets an error back */
	ut_asserteq(1, run_commandf("sata read %lx %x 1", addr, SATA_BLOCKS));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_ERR);
	ut_assert_console_end();

	unmap_sysmem(buf);

	return 0;
}
CMD_TEST(cmd_test_sata_read, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test writing blocks to the drive and reading them back */
static int cmd_test_sata_write(struct unit_test_state *uts)
{
	ulong src = CONFIG_SYS_LOAD_ADDR + 0x3000;
	ulong dst = CONFIG_SYS_LOAD_ADDR + 0x4000;
	u8 *sbuf, *dbuf;

	ut_assertok(start_sata(uts));

	sbuf = map_sysmem(src, 512);
	dbuf = map_sysmem(dst, 512);
	memset(sbuf, 0xa5, 512);
	memset(dbuf, '\0', 512);

	/* what is written reads back */
	ut_assertok(run_commandf("sata write %lx %x 1", src, SATA_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(WRITE_OK);
	ut_assert_console_end();

	ut_assertok(run_commandf("sata read %lx %x 1", dst, SATA_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_OK);
	ut_assert_console_end();
	ut_asserteq_mem(sbuf, dbuf, 512);

	/* a write which runs off the end of the drive gets an error back */
	ut_asserteq(1, run_commandf("sata write %lx %x 1", src, SATA_BLOCKS));
	ut_assert_nextline_empty();
	ut_assert_nextline(WRITE_ERR);
	ut_assert_console_end();

	unmap_sysmem(dbuf);
	unmap_sysmem(sbuf);

	return 0;
}
CMD_TEST(cmd_test_sata_write, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test that stopping the controller drops the drive it found */
static int cmd_test_sata_stop(struct unit_test_state *uts)
{
	ut_assertok(start_sata(uts));

	ut_assertok(run_command("sata stop", 0));
	ut_assert_console_end();
	ut_assertnull(blk_get_devnum_by_uclass_id(UCLASS_AHCI, 0));

	/*
	 * any sub-command but stop starts the controller again, so the drive
	 * comes back, empty, as if it had just been attached
	 */
	ut_assertok(run_command("sata info", 0));
	ut_assert_nextline("Device 0: " SATA_DRIVE);
	ut_assert_skip_to_linen("            Capacity:");
	ut_assert_console_end();
	ut_assertnonnull(blk_get_devnum_by_uclass_id(UCLASS_AHCI, 0));

	return 0;
}
CMD_TEST(cmd_test_sata_stop, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);

/* Test the command lines which the command refuses */
static int cmd_test_sata_usage(struct unit_test_state *uts)
{
	ut_assertok(start_sata(uts));

	/* a sub-command is needed */
	ut_asserteq(1, run_command("sata", 0));
	ut_assertok(check_usage(uts));

	/* and it must be one the command knows */
	ut_asserteq(1, run_command("sata bogus", 0));
	ut_assertok(check_usage(uts));

	/* a transfer needs an address, a block number and a count */
	ut_asserteq(1, run_command("sata read 1000 0", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("sata write 1000 0", 0));
	ut_assertok(check_usage(uts));

	/* an option is not a sub-command */
	ut_asserteq(1, run_command("sata -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_sata_usage, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
