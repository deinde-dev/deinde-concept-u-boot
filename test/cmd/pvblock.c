// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the pvblock command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <command.h>
#include <console.h>
#include <dm.h>
#include <mapmem.h>
#include <dm/device-internal.h>
#include <test/cmd.h>
#include <test/ut.h>

/* number of blocks in the emulated device, from its driver's default */
#define PVBLOCK_BLOCKS	0x1000

/* a block well inside the device */
#define PVBLOCK_BLOCK	0x100

/* how the emulated device identifies itself */
#define PVBLOCK_DEVICE	"Vendor: Sandbox Rev: 1 Prod: Virtual disk"

/* the last line of the help text, which ends the usage message */
#define PVBLOCK_USAGE_LAST	"    to/from memory address `addr'"

/*
 * The lines a transfer prints, the block number being in decimal, so 256 for
 * PVBLOCK_BLOCK and 4096 for PVBLOCK_BLOCKS, just past the end of the device.
 * The emulator refuses such a transfer outright, so -EINVAL appears in place
 * of the number of blocks moved.
 */
#define READ_OK \
	"pvblock read: device 0 block # 256, count 1 ... 1 blocks read: OK"
#define READ_ERR \
	"pvblock read: device 0 block # 4096, count 1 ... -22 blocks read: ERROR"
#define WRITE_OK \
	"pvblock write: device 0 block # 256, count 1 ... 1 blocks written: OK"
#define WRITE_ERR \
	"pvblock write: device 0 block # 4096, count 1 ... -22 blocks written: ERROR"

/* an erase reports -ENOSYS, the device having no erase operation */
#define ERASE_ERR \
	"pvblock erase: device 0 block # 256, count 1 ... -38 blocks erased: ERROR"

/**
 * start_pvblock() - Bind the emulator and check its block device is there
 *
 * A guest binds its devices from what the hypervisor offers, before any
 * sub-command runs, and the sandbox emulator does the same from its
 * devicetree node. The test devicetree has no such node, since the block
 * devices in test/dm/blk.c are counted there, so bind the emulator here as
 * pvblock_init() does for the Xen front end. Each test gets a fresh
 * driver-model state, so every test binds it again.
 *
 * @uts: Test state
 * Return: 0 if the device is ready, 1 on failure
 */
static int start_pvblock(struct unit_test_state *uts)
{
	struct driver_info info = { .name = "sandbox_pvblock" };
	struct blk_desc *desc;
	struct udevice *dev;

	ut_assertok(device_bind_by_name(uts->root, false, &info, &dev));

	desc = blk_get_devnum_by_uclass_id(UCLASS_PVBLOCK, 0);
	ut_assertnonnull(desc);
	ut_asserteq(PVBLOCK_BLOCKS, desc->lba);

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
	ut_assert_nextline("pvblock - Para-virtualized block device");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_line(PVBLOCK_USAGE_LAST);
	ut_assert_console_end();

	return 0;
}

/* Test the sub-commands which report on the devices */
static int cmd_test_pvblock_base(struct unit_test_state *uts)
{
	ut_assertok(start_pvblock(uts));

	/* the listing shows the device the emulator provides */
	ut_assertok(run_command("pvblock info", 0));
	ut_assert_nextline("Device 0: " PVBLOCK_DEVICE);
	ut_assert_nextline("            Type: Hard Disk");
	ut_assert_nextline("            Capacity: 2.0 MB = 0.0 GB (4096 x 512)");
	ut_assert_console_end();

	/* the current device is that one, and says so by its own name */
	ut_assertok(run_command("pvblock device", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("pvblock device 0: " PVBLOCK_DEVICE);
	ut_assert_skip_to_linen("            Capacity:");
	ut_assert_console_end();

	/* selecting it reports the device and then says that it is current */
	ut_assertok(run_command("pvblock device 0", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Device 0: " PVBLOCK_DEVICE);
	ut_assert_skip_to_line("... is now current device");
	ut_assert_console_end();

	/* the emulated device has no partition table, which is not a failure */
	ut_assertok(run_command("pvblock part", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("no pvblock partition table available");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pvblock_base, UTF_CONSOLE | UTF_DM);

/* Test the sub-commands when the device asked for is not there */
static int cmd_test_pvblock_missing(struct unit_test_state *uts)
{
	ut_assertok(start_pvblock(uts));

	/* there is one device, so a high device number finds nothing */
	ut_asserteq(1, run_command("pvblock device 99", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Device 99: unknown device");
	ut_assert_console_end();

	ut_asserteq(1, run_command("pvblock part 99", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("pvblock device 99 not available");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pvblock_missing, UTF_CONSOLE | UTF_DM);

/* Test the erase which the shared code accepts and the device cannot do */
static int cmd_test_pvblock_erase(struct unit_test_state *uts)
{
	ut_assertok(start_pvblock(uts));

	/*
	 * the help text does not mention erase, but the sub-commands shared
	 * with the other block commands accept it
	 */
	ut_asserteq(1, run_commandf("pvblock erase %x 1", PVBLOCK_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(ERASE_ERR);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pvblock_erase, UTF_CONSOLE | UTF_DM);

/* Test reading blocks from the device into memory */
static int cmd_test_pvblock_read(struct unit_test_state *uts)
{
	ulong addr = CONFIG_SYS_LOAD_ADDR + 0x3000;
	u8 *buf;

	ut_assertok(start_pvblock(uts));

	buf = map_sysmem(addr, 512);
	memset(buf, 0xff, 512);

	ut_assertok(run_commandf("pvblock read %lx %x 1", addr, PVBLOCK_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_OK);
	ut_assert_console_end();

	/* the device starts out empty, so the memory is now clear */
	ut_asserteq(0, buf[0]);
	ut_asserteq(0, buf[511]);

	/* a read which runs off the end of the device gets an error back */
	ut_asserteq(1, run_commandf("pvblock read %lx %x 1", addr,
				    PVBLOCK_BLOCKS));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_ERR);
	ut_assert_console_end();

	unmap_sysmem(buf);

	return 0;
}
CMD_TEST(cmd_test_pvblock_read, UTF_CONSOLE | UTF_DM);

/* Test writing blocks to the device and reading them back */
static int cmd_test_pvblock_write(struct unit_test_state *uts)
{
	ulong src = CONFIG_SYS_LOAD_ADDR + 0x3000;
	ulong dst = CONFIG_SYS_LOAD_ADDR + 0x4000;
	u8 *sbuf, *dbuf;

	ut_assertok(start_pvblock(uts));

	sbuf = map_sysmem(src, 512);
	dbuf = map_sysmem(dst, 512);
	memset(sbuf, 0xa5, 512);
	memset(dbuf, '\0', 512);

	/* what is written reads back */
	ut_assertok(run_commandf("pvblock write %lx %x 1", src, PVBLOCK_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(WRITE_OK);
	ut_assert_console_end();

	ut_assertok(run_commandf("pvblock read %lx %x 1", dst, PVBLOCK_BLOCK));
	ut_assert_nextline_empty();
	ut_assert_nextline(READ_OK);
	ut_assert_console_end();
	ut_asserteq_mem(sbuf, dbuf, 512);

	/* a write which runs off the end of the device gets an error back */
	ut_asserteq(1, run_commandf("pvblock write %lx %x 1", src,
				    PVBLOCK_BLOCKS));
	ut_assert_nextline_empty();
	ut_assert_nextline(WRITE_ERR);
	ut_assert_console_end();

	unmap_sysmem(dbuf);
	unmap_sysmem(sbuf);

	return 0;
}
CMD_TEST(cmd_test_pvblock_write, UTF_CONSOLE | UTF_DM);

/* Test the command lines which the command refuses */
static int cmd_test_pvblock_usage(struct unit_test_state *uts)
{
	ut_assertok(start_pvblock(uts));

	/* a sub-command is needed */
	ut_asserteq(1, run_command("pvblock", 0));
	ut_assertok(check_usage(uts));

	/* and it must be one the command knows */
	ut_asserteq(1, run_command("pvblock bogus", 0));
	ut_assertok(check_usage(uts));

	/* a transfer needs an address, a block number and a count */
	ut_asserteq(1, run_command("pvblock read 1000 0", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("pvblock write 1000 0", 0));
	ut_assertok(check_usage(uts));

	/* an option is not a sub-command */
	ut_asserteq(1, run_command("pvblock -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_pvblock_usage, UTF_CONSOLE | UTF_DM);
