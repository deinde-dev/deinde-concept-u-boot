// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the flinfo, erase and protect commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <flash.h>
#include <malloc.h>
#include <mapmem.h>
#include <linux/bitops.h>
#include <linux/string.h>
#include <test/cmd.h>
#include <test/ut.h>

/* number of bytes the programming tests copy into the flash */
#define PROG_SIZE	0x10

/* the one bank sandbox emulates, as flinfo announces it */
#define BANK		"Bank # 1: sandbox NOR flash"

/* what erase reports when it is asked for a protected sector */
#define ERASE_PROT \
	"Erase Flash Sectors 0-0 in Bank # 1 - Warning: 1 protected " \
	"sectors will not be erased!"

/**
 * check_sectors() - Check the sector listing which flinfo shows
 *
 * The listing holds five sectors per line, so the whole of the emulated bank
 * is on one line, with each address followed by its protection state.
 *
 * @uts: Test state
 * @prot_mask: Bit mask of the sectors expected to be protected
 * Return: 0 if OK, 1 on failure
 */
static int check_sectors(struct unit_test_state *uts, uint prot_mask)
{
	flash_info_t *info = &flash_info[0];
	const char *ro = " (RO)";
	const char *rw = "     ";

	ut_assert_nextline("  Size: 256 KB in 4 Sectors");
	ut_assert_nextline("  Sector Start Addresses:");

	/* the padding after the last address is left off the comparison */
	ut_assert_nextlinen("    %08lX%s %08lX%s %08lX%s %08lX",
			    info->start[0], prot_mask & BIT(0) ? ro : rw,
			    info->start[1], prot_mask & BIT(1) ? ro : rw,
			    info->start[2], prot_mask & BIT(2) ? ro : rw,
			    info->start[3]);

	return 0;
}

/**
 * flash_reset() - Put the emulated bank back the way it starts out
 *
 * Every test shares the one device, so each must leave it unprotected and
 * fully erased.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int flash_reset(struct unit_test_state *uts)
{
	ut_assertok(run_command("protect off all", 0));
	ut_assertok(run_command("erase all", 0));
	console_record_reset();

	return 0;
}

/* Test that flinfo describes the one bank sandbox has */
static int cmd_test_flinfo_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("flinfo", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline(BANK);
	ut_assertok(check_sectors(uts, 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_flinfo_base, UTF_CONSOLE);

/* Test flinfo with a bank number, including one which does not exist */
static int cmd_test_flinfo_bank(struct unit_test_state *uts)
{
	ut_assertok(run_command("flinfo 1", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline(BANK);
	ut_assertok(check_sectors(uts, 0));
	ut_assert_console_end();

	/* the banks are numbered from one, so neither 0 nor 2 is there */
	ut_asserteq(1, run_command("flinfo 0", 0));
	ut_assert_nextline("Only FLASH Banks # 1 ... # 1 supported");
	ut_asserteq(1, run_command("flinfo 2", 0));
	ut_assert_nextline("Only FLASH Banks # 1 ... # 1 supported");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_flinfo_bank, UTF_CONSOLE);

/* Test erasing a whole bank and ranges of sectors */
static int cmd_test_erase_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("erase all", 0));
	ut_assert_nextlinen("Erase Flash Bank # 1");
	ut_assert_nextline(".... done");
	ut_assert_console_end();

	ut_assertok(run_command("erase bank 1", 0));
	ut_assert_nextlinen("Erase Flash Bank # 1");
	ut_assert_nextline(".... done");
	ut_assert_console_end();

	/* a sector range in bank 1, with the sectors counted from zero */
	ut_assertok(run_command("erase 1:1-2", 0));
	ut_assert_nextlinen("Erase Flash Sectors 1-2 in Bank # 1");
	ut_assert_nextline(".. done");
	ut_assert_console_end();

	/* a single sector needs no range */
	ut_assertok(run_command("erase 1:3", 0));
	ut_assert_nextlinen("Erase Flash Sectors 3-3 in Bank # 1");
	ut_assert_nextline(". done");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_erase_base, UTF_CONSOLE);

/* Test erasing an address range, given as two addresses or as a length */
static int cmd_test_erase_addr(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	ulong sect_size = info->start[1] - info->start[0];

	ut_assertok(run_commandf("erase %lx %lx", info->start[0],
				 info->start[1] - 1));
	ut_assert_nextline_empty();
	ut_assert_nextline(". done");
	ut_assert_nextline("Erased 1 sectors");
	ut_assert_console_end();

	/* a length which stops part-way through a sector rounds up to it */
	ut_assertok(run_commandf("erase %lx +%lx", info->start[1],
				 sect_size + 1));
	ut_assert_nextline_empty();
	ut_assert_nextline(".. done");
	ut_assert_nextline("Erased 2 sectors");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_erase_addr, UTF_CONSOLE);

/* Test the error paths of the erase command */
static int cmd_test_erase_err(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];

	/* the command needs at least one argument */
	ut_asserteq(1, run_command("erase", 0));
	ut_assert_nextline("erase - erase FLASH memory");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	console_record_reset();

	/* there is no sector 9 */
	ut_asserteq(1, run_command("erase 1:9", 0));
	ut_assert_nextline("Bad sector specification");

	/* nor a bank 2 */
	ut_asserteq(1, run_command("erase bank 2", 0));
	ut_assert_nextline("Only FLASH Banks # 1 ... # 1 supported");

	/* an address which is not a number at all */
	ut_asserteq(1, run_command("erase zz 100", 0));
	ut_assert_nextline("Bad address format");

	/* an address range which is nowhere near the flash */
	ut_asserteq(1, run_command("erase 100 200", 0));
	ut_assert_nextline(
		"Error: start and/or end address not on sector boundary");

	/* a range which starts in the flash but not on a sector boundary */
	ut_asserteq(1, run_commandf("erase %lx %lx", info->start[0] + 1,
				    info->start[1] - 1));
	ut_assert_nextline("Error: start address not on sector boundary");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_erase_err, UTF_CONSOLE);

/* Test protecting and unprotecting the whole bank */
static int cmd_test_protect_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("protect on all", 0));
	ut_assert_nextline("Protect Flash Bank # 1");
	ut_assert_console_end();

	/* every sector is now shown as read-only */
	ut_assertok(run_command("flinfo", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline(BANK);
	ut_assertok(check_sectors(uts, GENMASK(3, 0)));
	console_record_reset();

	ut_assertok(run_command("protect off all", 0));
	ut_assert_nextline("Un-Protect Flash Bank # 1");
	ut_assert_console_end();

	ut_assertok(flash_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_protect_base, UTF_CONSOLE);

/* Test that a protected sector is neither erased nor programmed */
static int cmd_test_protect_sect(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	void *buf;
	ulong src;

	ut_assertok(run_command("protect on 1:0", 0));
	ut_assert_nextline("Protect Flash Sectors 0-0 in Bank # 1");
	ut_assert_console_end();

	/* the erase leaves that sector alone and says so */
	ut_assertok(run_command("erase 1:0", 0));
	ut_assert_nextline(ERASE_PROT);
	ut_assert_nextline(" done");
	ut_assert_console_end();

	buf = malloc(PROG_SIZE);
	ut_assertnonnull(buf);
	memset(buf, 0x5a, PROG_SIZE);
	src = map_to_sysmem(buf);

	ut_asserteq(1, run_commandf("cp.b %lx %lx %x", src, info->start[0],
				    PROG_SIZE));
	ut_assert_nextline(
		"Copy to Flash... Can't write to protected Flash sectors");
	ut_assert_console_end();

	ut_assertok(run_command("protect off 1:0", 0));
	ut_assert_nextline("Un-Protect Flash Sectors 0-0 in Bank # 1");
	ut_assert_console_end();

	free(buf);
	ut_assertok(flash_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_protect_sect, UTF_CONSOLE);

/* Test the error paths of the protect command */
static int cmd_test_protect_err(struct unit_test_state *uts)
{
	/* the command needs an 'on' or 'off' and something to act on */
	ut_asserteq(1, run_command("protect", 0));
	ut_assert_nextline("protect - enable or disable FLASH write protection");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	console_record_reset();

	/* the first argument must be 'on' or 'off' */
	ut_asserteq(1, run_command("protect maybe all", 0));
	ut_assert_nextline("protect - enable or disable FLASH write protection");
	console_record_reset();

	ut_asserteq(1, run_command("protect on 1:9", 0));
	ut_assert_nextline("Bad sector specification");

	ut_asserteq(1, run_command("protect on bank 2", 0));
	ut_assert_nextline("Only FLASH Banks # 1 ... # 1 supported");

	ut_asserteq(1, run_command("protect on zz 100", 0));
	ut_assert_nextline("Bad address format");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_protect_err, UTF_CONSOLE);

/* Test programming the flash, which can only clear bits */
static int cmd_test_flash_program(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	void *buf;
	ulong src;

	buf = malloc(PROG_SIZE);
	ut_assertnonnull(buf);
	memset(buf, 0x5a, PROG_SIZE);
	src = map_to_sysmem(buf);

	/* an erased sector takes any value */
	ut_assertok(run_commandf("cp.b %lx %lx %x", src, info->start[0],
				 PROG_SIZE));
	ut_assert_nextline("Copy to Flash... done");

	/* writing the same value again clears no further bits */
	ut_assertok(run_commandf("cp.b %lx %lx %x", src, info->start[0],
				 PROG_SIZE));
	ut_assert_nextline("Copy to Flash... done");

	/* a value needing a bit which the flash has cleared is refused */
	memset(buf, 0xa5, PROG_SIZE);
	ut_asserteq(1, run_commandf("cp.b %lx %lx %x", src, info->start[0],
				    PROG_SIZE));
	ut_assert_nextline("Copy to Flash... Flash not Erased");

	/* once the sector is erased it takes the new value */
	ut_assertok(run_command("erase 1:0", 0));
	ut_assert_nextlinen("Erase Flash Sectors 0-0 in Bank # 1");
	ut_assert_nextline(". done");
	ut_assertok(run_commandf("cp.b %lx %lx %x", src, info->start[0],
				 PROG_SIZE));
	ut_assert_nextline("Copy to Flash... done");

	/* a write which runs off the end of the bank is refused */
	ut_asserteq(1, run_commandf("cp.b %lx %lx %x", src,
				    info->start[0] + info->size - 4,
				    PROG_SIZE));
	ut_assert_nextline("Copy to Flash... Outside available Flash");
	ut_assert_console_end();

	free(buf);
	ut_assertok(flash_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_flash_program, UTF_CONSOLE);
