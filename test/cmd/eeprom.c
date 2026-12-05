// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the eeprom command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <mapmem.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the EEPROM which sandbox has on bus 0, named and as a bus and chip address */
#define DEV_NAME	"eeprom@2c"
#define DEV_BUS		"0 2c"

/* memory for the read and write sub-commands */
#define MEM_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x2000)
#define MEM_SIZE	0x10

/*
 * Bytes of the chip these tests use. The devicetree gives the bootcount two
 * bytes at 0x0a and a MAC address six at 0x18, so keep below both
 */
#define SCRATCH		8

/* where the devicetree puts the MAC address, and what the emulator holds */
#define MAC_OFFSET	0x18
#define MAC_SIZE	6
static const u8 mac[MAC_SIZE] = { 0x02, 0x00, 0x11, 0x22, 0x33, 0x45 };

/* Check the message a transfer shows, with the chip address it reports */
static int check_line(struct unit_test_state *uts, const char *op, ulong chip,
		      ulong addr, uint off, uint cnt)
{
	ut_assert_nextline_empty();
	ut_assert_nextline(
		"EEPROM @0x%lX %s: addr 0x%08lx  off 0x%04x  count %d ... done",
		chip, op, addr, off, cnt);
	ut_assert_console_end();

	return 0;
}

/* Put the bytes this file uses back as they were, as the i2c tests do */
static int clear_chip(struct unit_test_state *uts)
{
	u8 *buf;

	buf = map_sysmem(MEM_ADDR, MEM_SIZE);
	memset(buf, '\0', MEM_SIZE);
	unmap_sysmem(buf);

	ut_assertok(run_commandf("eeprom write %lx 0 %x", (ulong)MEM_ADDR,
				 SCRATCH));
	ut_assertok(check_line(uts, "write", 0, MEM_ADDR, 0, SCRATCH));

	return 0;
}

/* Test writing memory to the chip and reading it back */
static int cmd_test_eeprom_base(struct unit_test_state *uts)
{
	u8 *buf;
	int i;

	buf = map_sysmem(MEM_ADDR, MEM_SIZE);
	memset(buf, '\0', MEM_SIZE);
	for (i = 0; i < SCRATCH; i++)
		buf[i] = 0x10 + i;

	ut_assertok(run_commandf("eeprom write %lx 0 %x", (ulong)MEM_ADDR,
				 SCRATCH));
	ut_assertok(check_line(uts, "write", 0, MEM_ADDR, 0, SCRATCH));

	/* read it back into the second half of the buffer */
	ut_assertok(run_commandf("eeprom read %lx 0 %x",
				 (ulong)MEM_ADDR + SCRATCH, SCRATCH));
	ut_assertok(check_line(uts, "read", 0, MEM_ADDR + SCRATCH, 0, SCRATCH));
	for (i = 0; i < SCRATCH; i++)
		ut_asserteq(0x10 + i, buf[SCRATCH + i]);

	/* an offset within the chip is honoured */
	ut_assertok(run_commandf("eeprom read %lx 2 4",
				 (ulong)MEM_ADDR + SCRATCH));
	ut_assertok(check_line(uts, "read", 0, MEM_ADDR + SCRATCH, 2, 4));
	ut_asserteq(0x12, buf[SCRATCH]);
	ut_asserteq(0x15, buf[SCRATCH + 3]);

	unmap_sysmem(buf);
	ut_assertok(clear_chip(uts));

	return 0;
}
CMD_TEST(cmd_test_eeprom_base, UTF_CONSOLE);

/* Test the devices the command lists */
static int cmd_test_eeprom_list(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_I2C_EEPROM))
		return -EAGAIN;

	ut_assertok(run_command("eeprom list", 0));
	ut_assert_nextline(DEV_NAME " (i2c_eeprom)");
	ut_assert_nextline("bootcount@10 (i2c_eeprom_partition)");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_eeprom_list, UTF_CONSOLE);

/* Test the three ways of naming the chip */
static int cmd_test_eeprom_dev(struct unit_test_state *uts)
{
	u8 *buf;

	buf = map_sysmem(MEM_ADDR, MEM_SIZE);

	/* with no device the first one driver model knows about is used */
	memset(buf, '\0', MEM_SIZE);
	ut_assertok(run_commandf("eeprom read %lx %x %x", (ulong)MEM_ADDR,
				 MAC_OFFSET, MAC_SIZE));
	ut_assertok(check_line(uts, "read", 0, MEM_ADDR, MAC_OFFSET, MAC_SIZE));
	ut_asserteq_mem(mac, buf, MAC_SIZE);

	/* the same chip by name */
	memset(buf, '\0', MEM_SIZE);
	ut_assertok(run_commandf("eeprom read %s %lx %x %x", DEV_NAME,
				 (ulong)MEM_ADDR, MAC_OFFSET, MAC_SIZE));
	ut_assertok(check_line(uts, "read", 0, MEM_ADDR, MAC_OFFSET, MAC_SIZE));
	ut_asserteq_mem(mac, buf, MAC_SIZE);

	/*
	 * and by bus and chip address, which goes through the I2C bus rather
	 * than the EEPROM uclass, so the address appears in the message
	 */
	memset(buf, '\0', MEM_SIZE);
	ut_assertok(run_commandf("eeprom read %s %lx %x %x", DEV_BUS,
				 (ulong)MEM_ADDR, MAC_OFFSET, MAC_SIZE));
	ut_assertok(check_line(uts, "read", 0x2c, MEM_ADDR, MAC_OFFSET,
			       MAC_SIZE));
	ut_asserteq_mem(mac, buf, MAC_SIZE);

	unmap_sysmem(buf);

	return 0;
}
CMD_TEST(cmd_test_eeprom_dev, UTF_CONSOLE);

/* Test a chip address with no bus, which leaves the bus unset */
static int cmd_test_eeprom_nobus(struct unit_test_state *uts)
{
	ut_asserteq(1, run_commandf("eeprom read 2c %lx 0 4",
				    (ulong)MEM_ADDR));
	ut_assert_nextline_empty();
	ut_assert_nextline(
		"EEPROM @0x2C read: addr 0x%08lx  off 0x0000  count 4 ... eeprom_rw_block: Cannot find udev for a bus -1",
		(ulong)MEM_ADDR);
	ut_assert_nextline("done");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_eeprom_nobus, UTF_CONSOLE);

/* Test what the command refuses */
static int cmd_test_eeprom_usage(struct unit_test_state *uts)
{
	/* the command needs a sub-command */
	ut_asserteq(1, run_command("eeprom", 0));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_linen("eeprom read ");
	console_record_reset();

	/* a word which is none of the sub-commands it knows */
	ut_asserteq(1, run_command("eeprom fred", 0));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	/* a read needs an address, an offset and a count */
	ut_asserteq(1, run_command("eeprom read", 0));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	/* and no more than those, with a device in front of them */
	ut_asserteq(1, run_commandf("eeprom read %s %lx 0 4 8", DEV_BUS,
				    (ulong)MEM_ADDR));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	/* a device which is neither a name nor a number */
	ut_asserteq(1, run_commandf("eeprom read fred %lx 0 4",
				    (ulong)MEM_ADDR));
	ut_assert_nextline("Can't get eeprom device: fred");
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	/* an address which is not a number, which would otherwise be -1 */
	ut_asserteq(1, run_command("eeprom read zz 0 4", 0));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	/* as are an offset and a count which are not numbers */
	ut_asserteq(1, run_commandf("eeprom read %lx zz 4", (ulong)MEM_ADDR));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	ut_asserteq(1, run_commandf("eeprom write %lx 0 zz", (ulong)MEM_ADDR));
	ut_assert_nextline("eeprom - EEPROM sub-system");
	console_record_reset();

	return 0;
}
CMD_TEST(cmd_test_eeprom_usage, UTF_CONSOLE);
