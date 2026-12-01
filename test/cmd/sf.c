// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the sf command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <errno.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Geometry of the m25p16 which sandbox emulates, backed by spi.bin */
#define SF_SIZE		0x200000
#define SF_SECTOR	0x10000
#define SF_PAGE		0x100

/*
 * Sector the tests work in. It is the last one of the chip, leaving the
 * 'nor-fit' partition at the start of spi.bin to test/boot/imagemap.c
 */
#define SF_OFF		(SF_SIZE - SF_SECTOR)

/* Memory the tests write from and read into */
#define SRC_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xa000)
#define DEST_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0xb000)

/* Message the m25p16 emulation shows when the command probes it */
#define PROBE_MSG \
	"SF:    Detected m25p16 with page size 256 Bytes, erase size 64 KiB, total 2 MiB"

/* First line of the usage message */
#define USAGE_LINE	"sf - SPI flash sub-system"

/**
 * setup_sf() - Select the emulated SPI flash
 *
 * The command holds the selected flash in a static, so each test probes for
 * itself rather than relying on what an earlier one left behind.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int setup_sf(struct unit_test_state *uts)
{
	ut_assertok(run_command("sf probe", 0));
	ut_assert_nextline(PROBE_MSG);
	ut_assert_console_end();

	return 0;
}

/**
 * fill_mem() - Put a known pattern in memory
 *
 * @addr: Address to write to
 * @len: Number of bytes to write
 * @seed: Value of the first byte; each byte after it is one greater
 */
static void fill_mem(ulong addr, uint len, u8 seed)
{
	u8 *ptr = map_sysmem(addr, len);
	uint i;

	for (i = 0; i < len; i++)
		ptr[i] = seed + i;
	unmap_sysmem(ptr);
}

/* Test probing the flash and reading from it */
static int cmd_test_sf_base(struct unit_test_state *uts)
{
	ut_assertok(setup_sf(uts));

	ut_assertok(run_commandf("sf read %lx %x %x", DEST_ADDR, SF_OFF,
				 SF_PAGE));
	ut_assert_nextline("device 0 offset 0x%x, size 0x%x", SF_OFF, SF_PAGE);
	ut_assert_nextline("SF: %d bytes @ %#x Read: OK", SF_PAGE, SF_OFF);
	ut_assert_console_end();

	/* Without a length the read covers the rest of the chip */
	ut_assertok(run_commandf("sf read %lx %x", DEST_ADDR, SF_OFF));
	ut_assert_nextline("device 0 offset 0x%x, size 0x%x", SF_OFF,
			   SF_SECTOR);
	ut_assert_nextline("SF: %d bytes @ %#x Read: OK", SF_SECTOR, SF_OFF);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sf_base, UTF_CONSOLE);

/* Test erasing a sector, both with a length and with the '+length' form */
static int cmd_test_sf_erase(struct unit_test_state *uts)
{
	u8 *ptr;
	uint i;

	ut_assertok(setup_sf(uts));

	ut_assertok(run_commandf("sf erase %x %x", SF_OFF, SF_SECTOR));
	ut_assert_nextline("SF: %d bytes @ %#x Erased: OK", SF_SECTOR, SF_OFF);
	ut_assert_console_end();

	/* Every byte of an erased sector reads as 0xff */
	fill_mem(DEST_ADDR, SF_PAGE, 0);
	ut_assertok(run_commandf("sf read %lx %x %x", DEST_ADDR, SF_OFF,
				 SF_PAGE));
	console_record_reset();
	ptr = map_sysmem(DEST_ADDR, SF_PAGE);
	for (i = 0; i < SF_PAGE; i++)
		ut_asserteq(0xff, ptr[i]);
	unmap_sysmem(ptr);

	/* A '+length' is rounded up to the sector size */
	ut_assertok(run_commandf("sf erase %x +1", SF_OFF));
	ut_assert_nextline("SF: %d bytes @ %#x Erased: OK", SF_SECTOR, SF_OFF);
	ut_assert_console_end();

	/* A length which is not a number shows the usage message */
	ut_asserteq(1, run_commandf("sf erase %x +z", SF_OFF));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sf_erase, UTF_CONSOLE);

/* Test writing to the flash and reading the data back */
static int cmd_test_sf_write(struct unit_test_state *uts)
{
	u8 *src, *dest;

	ut_assertok(setup_sf(uts));

	ut_assertok(run_commandf("sf erase %x %x", SF_OFF, SF_SECTOR));
	console_record_reset();

	fill_mem(SRC_ADDR, SF_PAGE, 0x40);
	ut_assertok(run_commandf("sf write %lx %x %x", SRC_ADDR, SF_OFF,
				 SF_PAGE));
	ut_assert_nextline("device 0 offset 0x%x, size 0x%x", SF_OFF, SF_PAGE);
	ut_assert_nextline("SF: %d bytes @ %#x Written: OK", SF_PAGE, SF_OFF);
	ut_assert_console_end();

	fill_mem(DEST_ADDR, SF_PAGE, 0);
	ut_assertok(run_commandf("sf read %lx %x %x", DEST_ADDR, SF_OFF,
				 SF_PAGE));
	console_record_reset();
	src = map_sysmem(SRC_ADDR, SF_PAGE);
	dest = map_sysmem(DEST_ADDR, SF_PAGE);
	ut_asserteq_mem(src, dest, SF_PAGE);
	unmap_sysmem(src);
	unmap_sysmem(dest);

	return 0;
}
CMD_TEST(cmd_test_sf_write, UTF_CONSOLE);

/* Test that update writes only the sectors which need to change */
static int cmd_test_sf_update(struct unit_test_state *uts)
{
	ut_assertok(setup_sf(uts));

	/* Start from an erased sector, so that the first update has work */
	ut_assertok(run_commandf("sf erase %x %x", SF_OFF, SF_SECTOR));
	console_record_reset();

	fill_mem(SRC_ADDR, SF_PAGE, 0x80);
	ut_assertok(run_commandf("sf update %lx %x %x", SRC_ADDR, SF_OFF,
				 SF_PAGE));
	ut_assert_nextline("device 0 offset 0x%x, size 0x%x", SF_OFF, SF_PAGE);

	/*
	 * The speed and the time taken are on the end of the line, so check
	 * only as far as the byte counts. The command puts a '\r' in front of
	 * the line to rub out its progress report
	 */
	ut_assert_nextlinen("\r256 bytes written, 0 bytes skipped");
	ut_assert_console_end();

	/* The second update has nothing to do */
	ut_assertok(run_commandf("sf update %lx %x %x", SRC_ADDR, SF_OFF,
				 SF_PAGE));
	ut_assert_nextline("device 0 offset 0x%x, size 0x%x", SF_OFF, SF_PAGE);
	ut_assert_nextlinen("\r0 bytes written, 256 bytes skipped");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sf_update, UTF_CONSOLE);

/* Test selecting a flash by bus and chip select, speed and mode */
static int cmd_test_sf_probe(struct unit_test_state *uts)
{
	/* Sandbox has a second chip on the same bus */
	ut_assertok(run_command("sf probe 0:1", 0));
	ut_assert_nextline(PROBE_MSG);
	ut_assert_console_end();

	/* A speed and a mode are taken from the command line, not the DT */
	ut_assertok(run_command("sf probe 0:0 1000000 3", 0));
	ut_assert_nextline(PROBE_MSG);
	ut_assert_console_end();

	/*
	 * A chip select which does not exist fails. The SPI uclass logs the
	 * reason as well, so skip to the command's own message
	 */
	ut_asserteq(1, run_command("sf probe 0:5", 0));
	ut_assert_skip_to_line("Failed to initialize SPI flash at 0:5 (error %d)",
			       -EINVAL);
	ut_assert_console_end();

	/* So does a bus and chip select which is not a pair of numbers */
	ut_asserteq(1, run_command("sf probe 0:", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	ut_asserteq(1, run_command("sf probe 0:z", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sf_probe, UTF_CONSOLE);

/* Test the protect sub-command, which the sandbox flash does not support */
static int cmd_test_sf_protect(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_SPI_FLASH_LOCK))
		return -EAGAIN;

	ut_assertok(setup_sf(uts));

	/*
	 * Nothing is locked, so unlocking a region has nothing to do and
	 * succeeds
	 */
	ut_assertok(run_commandf("sf protect unlock %x %x", SF_OFF,
				 SF_SECTOR));
	ut_assert_console_end();

	/*
	 * Locking fails, since the emulation ignores a write to the status
	 * register and the driver notices that the block-protect bits have
	 * not taken. The command reports this with its return value alone
	 */
	ut_asserteq(1, run_commandf("sf protect lock %x %x", SF_OFF,
				    SF_SECTOR));
	ut_assert_console_end();

	/* Anything other than lock or unlock shows the usage message */
	ut_asserteq(1, run_commandf("sf protect hold %x %x", SF_OFF,
				    SF_SECTOR));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	/* Both numbers are checked */
	ut_asserteq(1, run_commandf("sf protect lock z %x", SF_SECTOR));
	ut_assert_nextline("start sector is not a valid number");
	ut_assert_console_end();

	ut_asserteq(1, run_commandf("sf protect lock %x z", SF_OFF));
	ut_assert_nextline("len is not a valid number");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sf_protect, UTF_CONSOLE);

/* Test the built-in erase, check, write and read test */
static int cmd_test_sf_test(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_SF_TEST))
		return -EAGAIN;

	ut_assertok(setup_sf(uts));

	/*
	 * Each stage reports the time it took and the speed it managed, so
	 * only the verdict can be checked
	 */
	ut_assertok(run_commandf("sf test %x %x", SF_OFF, SF_SECTOR));
	ut_assert_nextline("SPI flash test:");
	ut_assert_skip_to_line("Test passed");
	console_record_reset();

	/* A length which is not a number shows the usage message */
	ut_asserteq(1, run_commandf("sf test %x z", SF_OFF));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sf_test, UTF_CONSOLE);

/* Test that an operation must fit within the chip */
static int cmd_test_sf_bounds(struct unit_test_state *uts)
{
	ut_assertok(setup_sf(uts));

	/* A length which reaches past the end is refused */
	ut_asserteq(1, run_commandf("sf read %lx %x %x", DEST_ADDR, SF_OFF,
				    SF_SECTOR * 2));
	ut_assert_nextline("Size exceeds partition or device limit");
	ut_assert_console_end();

	/* So is an offset which starts at the end */
	ut_asserteq(1, run_commandf("sf read %lx %x %x", DEST_ADDR, SF_SIZE,
				    SF_PAGE));
	ut_assert_nextline("Offset exceeds device limit");
	ut_assert_console_end();

	/*
	 * The '+length' form rounds up after that check, so erase catches it
	 * for itself
	 */
	ut_asserteq(1, run_commandf("sf erase %x +%x", SF_OFF, SF_SECTOR + 1));
	ut_assert_nextline("ERROR: attempting erase past flash size (%#x)",
			   SF_SIZE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_sf_bounds, UTF_CONSOLE);

/* Test the usage message and the complaint when no flash is selected */
static int cmd_test_sf_usage(struct unit_test_state *uts)
{
	/* An unknown sub-command shows the usage message */
	ut_assertok(setup_sf(uts));
	ut_asserteq(1, run_command("sf nosuchthing", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	/* Each operation needs its arguments */
	ut_asserteq(1, run_command("sf read 0", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	ut_asserteq(1, run_command("sf erase 0", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	/* An address which is not a number is refused */
	ut_asserteq(1, run_commandf("sf read z %x %x", SF_OFF, SF_PAGE));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	/*
	 * A failed probe drops the selection, which is the only way to put the
	 * command back as it starts
	 */
	ut_asserteq(1, run_command("sf probe 0:5", 0));
	console_record_reset();

	ut_asserteq(1, run_commandf("sf read %lx %x %x", DEST_ADDR, SF_OFF,
				    SF_PAGE));
	ut_assert_nextline("No SPI flash selected. Please run `sf probe'");
	ut_assert_console_end();

	/*
	 * The command framework refuses an option before the command runs, so
	 * one is not mistaken for a sub-command
	 */
	ut_asserteq(1, run_command("sf -x", 0));
	ut_assert_nextline(USAGE_LINE);
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_sf_usage, UTF_CONSOLE);
