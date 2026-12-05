// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the tlv_eeprom command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <dm.h>
#include <i2c_eeprom.h>
#include <test/cmd.h>
#include <test/ut.h>

/*
 * Bytes of the chip which the write test puts back when it has finished. The
 * devicetree gives the bootcount two bytes at 0x0a and a MAC address six at
 * 0x18, so the whole area a TlvInfo block can reach has to come back as it was
 */
#define CHIP_SIZE	0x40

/* the empty block which the command starts with, since the chip holds none */
#define EMPTY_LEN	6
#define EMPTY_CRC	"0xD4431C18"

/* a MAC address which the command accepts, and the value it reports */
#define MAC		"02:00:11:22:33:44"

/* messages which are too long to write inline */
#define MSG_UNREAD \
	"Please read the EEPROM data first, using the 'tlv_eeprom read' command."
#define MSG_LOADED	"EEPROM data loaded from device to memory."
#define MSG_VERSION \
	"ERROR: Device version must be 255 or less. Value supplied: 300"
#define MSG_CRC \
	"WARNING: The CRC TLV is set automatically and cannot be set manually."

/* lines of the usage message which are too long to write inline */
#define USAGE_TOP \
	"tlv_eeprom - Display and program the system EEPROM data block."
#define USAGE_SYNOPSIS \
	"tlv_eeprom [read|write|set <type_code> <string_value>|erase|list]"
#define USAGE_PERMANENT \
	"    - Use 'tlv_eeprom write' to make changes permanent."
#define USAGE_REFRESH \
	"    - Use 'tlv_eeprom read' to refresh the in memory EEPROM data."

/**
 * get_chip() - Find the EEPROM which the command works on
 *
 * This is the first device of the uclass, which is the one the command calls
 * device 0.
 *
 * @uts: Test state
 * @devp: Returns the device
 * Return: 0 if OK, 1 on failure
 */
static int get_chip(struct unit_test_state *uts, struct udevice **devp)
{
	ut_assertok(uclass_first_device_err(UCLASS_I2C_EEPROM, devp));

	return 0;
}

/**
 * save_chip() - Read the bytes of the chip which a write can change
 *
 * @uts: Test state
 * @buf: Place to put them, CHIP_SIZE bytes
 * Return: 0 if OK, 1 on failure
 */
static int save_chip(struct unit_test_state *uts, u8 *buf)
{
	struct udevice *dev;

	ut_assertok(get_chip(uts, &dev));
	ut_assertok(i2c_eeprom_read(dev, 0, buf, CHIP_SIZE));

	return 0;
}

/**
 * restore_chip() - Put those bytes back, so later tests see what they expect
 *
 * @uts: Test state
 * @buf: Bytes which save_chip() read
 * Return: 0 if OK, 1 on failure
 */
static int restore_chip(struct unit_test_state *uts, const u8 *buf)
{
	struct udevice *dev;

	ut_assertok(get_chip(uts, &dev));
	ut_assertok(i2c_eeprom_write(dev, 0, buf, CHIP_SIZE));

	return 0;
}

/**
 * select_dev() - Select a device, which also forgets the copy in memory
 *
 * Each test starts with this, since the command keeps the device number and
 * whether it has read the contents in statics which outlive a test.
 *
 * @uts: Test state
 * @devnum: Device to select
 * Return: 0 if OK, 1 on failure
 */
static int select_dev(struct unit_test_state *uts, int devnum)
{
	ut_assertok(run_commandf("tlv_eeprom dev %d", devnum));
	ut_assert_console_end();

	return 0;
}

/**
 * read_chip() - Load the contents, which most sub-commands need
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int read_chip(struct unit_test_state *uts)
{
	ut_assertok(run_command("tlv_eeprom read", 0));
	ut_assert_nextline(MSG_LOADED);
	ut_assert_console_end();

	return 0;
}

/**
 * check_header() - Check the header and column titles which a display shows
 *
 * @uts: Test state
 * @devnum: Device the contents came from
 * @totallen: Length of the TLV fields which follow
 * Return: 0 if OK, 1 on failure
 */
static int check_header(struct unit_test_state *uts, int devnum, int totallen)
{
	ut_assert_nextline("TLV: %d", devnum);
	ut_assert_nextline("TlvInfo Header:");
	ut_assert_nextline("   Id String:    TlvInfo");
	ut_assert_nextline("   Version:      1");
	ut_assert_nextline("   Total Length: %d", totallen);
	ut_assert_nextline("TLV Name             Code Len Value");
	ut_assert_nextline("-------------------- ---- --- -----");

	return 0;
}

/**
 * check_empty() - Check a display of the empty block
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_empty(struct unit_test_state *uts)
{
	ut_assertok(check_header(uts, 0, EMPTY_LEN));
	ut_assert_nextline("CRC-32               0xFE   4 " EMPTY_CRC);
	ut_assert_nextline("Checksum is valid.");
	ut_assert_console_end();

	return 0;
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline(USAGE_TOP);
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(USAGE_SYNOPSIS);
	ut_assert_nextline("tlv_eeprom");
	ut_assert_nextline("    - With no arguments display the current contents.");
	ut_assert_nextline("tlv_eeprom dev [dev]");
	ut_assert_nextline("    - List devices or set current EEPROM device.");
	ut_assert_nextline("tlv_eeprom read");
	ut_assert_nextline("    - Load EEPROM data from device to memory.");
	ut_assert_nextline("tlv_eeprom write");
	ut_assert_nextline("    - Write the EEPROM data to persistent storage.");
	ut_assert_nextline("tlv_eeprom set <type_code> <string_value>");
	ut_assert_nextline("    - Set a field to a value.");
	ut_assert_nextline("    - If no string_value, field is deleted.");
	ut_assert_nextline(USAGE_PERMANENT);
	ut_assert_nextline("tlv_eeprom erase");
	ut_assert_nextline("    - Reset the in memory EEPROM data.");
	ut_assert_nextline(USAGE_REFRESH);
	ut_assert_nextline(USAGE_PERMANENT);
	ut_assert_nextline("tlv_eeprom list");
	ut_assert_nextline("    - List the understood TLV codes and names.");

	/* the help text ends in a newline, so the usage message does too */
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/* Test that 'tlv_eeprom' reads the contents and shows them */
static int cmd_test_tlv_eeprom_base(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));

	/* the chip holds no TlvInfo block, so the command starts an empty one */
	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_empty(uts));

	/* the contents are read once, so a second display says nothing new */
	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_empty(uts));

	/* 'read' says so, and only the first letter of a sub-command counts */
	ut_assertok(read_chip(uts));
	ut_assertok(run_command("tlv_eeprom reset", 0));
	ut_assert_nextline(MSG_LOADED);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_base, UTF_CONSOLE);

/* Test listing and selecting the devices */
static int cmd_test_tlv_eeprom_dev(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));

	/* both devices the chip provides, with the current one marked */
	ut_assertok(run_command("tlv_eeprom dev", 0));
	ut_assert_nextline("TLV: 0 (*)");
	ut_assert_nextline("TLV: 1");
	ut_assert_console_end();

	ut_assertok(select_dev(uts, 1));
	ut_assertok(run_command("tlv_eeprom dev", 0));
	ut_assert_nextline("TLV: 0");
	ut_assert_nextline("TLV: 1 (*)");
	ut_assert_console_end();

	/* the command keeps room for two devices only */
	ut_assertok(run_command("tlv_eeprom dev 2", 0));
	ut_assert_nextline("Invalid device number");
	ut_assert_console_end();

	ut_assertok(select_dev(uts, 0));

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_dev, UTF_CONSOLE);

/* Test the errors which the command reports */
static int cmd_test_tlv_eeprom_err(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));

	/* most sub-commands want the contents in memory first */
	ut_assertok(run_command("tlv_eeprom write", 0));
	ut_assert_nextline(MSG_UNREAD);
	ut_assert_console_end();

	ut_assertok(read_chip(uts));

	/* a value too large for its type code */
	ut_assertok(run_command("tlv_eeprom set 0x26 300", 0));
	ut_assert_nextline(MSG_VERSION);
	ut_assert_console_end();

	/* something which is not a MAC address */
	ut_assertok(run_command("tlv_eeprom set 0x24 zz", 0));
	ut_assert_nextline("ERROR: MAC address strlen() != 17 -- 2");
	ut_assert_nextline("ERROR: Bad MAC address format: zz");
	ut_assert_console_end();

	/* the CRC-32 field belongs to the command */
	ut_assertok(run_command("tlv_eeprom set 0xfe 1", 0));
	ut_assert_nextline(MSG_CRC);
	ut_assert_console_end();

	/*
	 * device 1 is a two-byte partition of the chip, so the header cannot be
	 * read from it
	 */
	ut_assertok(select_dev(uts, 1));
	ut_assertok(run_command("tlv_eeprom read", 0));
	ut_assert_nextline("Failed to read EEPROM data from device.");
	ut_assert_console_end();

	ut_assertok(select_dev(uts, 0));

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_err, UTF_CONSOLE);

/* Test the list of type codes */
static int cmd_test_tlv_eeprom_list(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));

	ut_assertok(run_command("tlv_eeprom list", 0));
	ut_assert_nextline("TLV Code    TLV Name");
	ut_assert_nextline("========    =================");
	ut_assert_nextline("0x21        Product Name");
	ut_assert_nextline("0x22        Part Number");
	ut_assert_nextline("0x23        Serial Number");
	ut_assert_nextline("0x24        Base MAC Address");
	ut_assert_nextline("0x25        Manufacture Date");
	ut_assert_nextline("0x26        Device Version");
	ut_assert_nextline("0x27        Label Revision");
	ut_assert_nextline("0x28        Platform Name");
	ut_assert_nextline("0x29        ONIE Version");
	ut_assert_nextline("0x2A        MAC Addresses");
	ut_assert_nextline("0x2B        Manufacturer");
	ut_assert_nextline("0x2C        Country Code");
	ut_assert_nextline("0x2D        Vendor Name");
	ut_assert_nextline("0x2E        Diag Version");
	ut_assert_nextline("0x2F        Service Tag");
	ut_assert_nextline("0xFD        Vendor Extension");
	ut_assert_nextline("0xFE        CRC-32");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_list, UTF_CONSOLE);

/* Test setting, replacing and deleting a field, and erasing the lot */
static int cmd_test_tlv_eeprom_set(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));

	/* a text field and a MAC address */
	ut_assertok(run_command("tlv_eeprom set 0x21 Sandbox", 0));
	ut_assert_console_end();
	ut_assertok(run_command("tlv_eeprom set 0x24 " MAC, 0));
	ut_assert_console_end();

	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_header(uts, 0, 23));
	ut_assert_nextline("Product Name         0x21   7 Sandbox");
	ut_assert_nextline("Base MAC Address     0x24   6 " MAC);
	ut_assert_nextline("CRC-32               0xFE   4 0x2F5767CE");
	ut_assert_nextline("Checksum is valid.");
	ut_assert_console_end();

	/* setting a field again deletes it and adds it at the end */
	ut_assertok(run_command("tlv_eeprom set 0x21 Other", 0));
	ut_assert_console_end();

	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_header(uts, 0, 21));
	ut_assert_nextline("Base MAC Address     0x24   6 " MAC);
	ut_assert_nextline("Product Name         0x21   5 Other");
	ut_assert_nextline("CRC-32               0xFE   4 0x5D731EBD");
	ut_assert_nextline("Checksum is valid.");
	ut_assert_console_end();

	/* with no value the field is deleted */
	ut_assertok(run_command("tlv_eeprom set 0x21", 0));
	ut_assert_console_end();

	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_header(uts, 0, 14));
	ut_assert_nextline("Base MAC Address     0x24   6 " MAC);
	ut_assert_nextline("CRC-32               0xFE   4 0x6A4CA40B");
	ut_assert_nextline("Checksum is valid.");
	ut_assert_console_end();

	/* erase works on the copy in memory, not on the chip */
	ut_assertok(run_command("tlv_eeprom erase", 0));
	ut_assert_nextline("EEPROM data in memory reset.");
	ut_assert_console_end();

	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_empty(uts));

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_set, UTF_CONSOLE);

/* Test that the command shows its usage message */
static int cmd_test_tlv_eeprom_usage(struct unit_test_state *uts)
{
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));

	/* a sub-command which does not match any of them */
	ut_asserteq(1, run_command("tlv_eeprom xyz", 0));
	ut_assertok(check_usage(uts));

	/* a sub-command which takes no arguments, given one */
	ut_asserteq(1, run_command("tlv_eeprom list extra", 0));
	ut_assertok(check_usage(uts));

	/* more arguments than the command accepts */
	ut_asserteq(1, run_command("tlv_eeprom set 0x21 a b", 0));
	ut_assertok(check_usage(uts));

	/* the command has no options, so the framework refuses one */
	ut_asserteq(1, run_command("tlv_eeprom -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_usage, UTF_CONSOLE);

/* Test writing the contents to the chip */
static int cmd_test_tlv_eeprom_write(struct unit_test_state *uts)
{
	u8 chip[CHIP_SIZE];

	/* the EEPROM driver waits 10ms for each byte-sized page it writes */
	ut_set_skip_delays(uts, true);

	ut_assertok(select_dev(uts, 0));
	ut_assertok(save_chip(uts, chip));
	ut_assertok(read_chip(uts));

	ut_assertok(run_command("tlv_eeprom set 0x23 1234567890", 0));
	ut_assert_console_end();
	ut_assertok(run_command("tlv_eeprom write", 0));
	ut_assert_nextline("Programming passed.");
	ut_assert_console_end();

	/* the chip holds the block now, so reading it again finds the field */
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));
	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_header(uts, 0, 18));
	ut_assert_nextline("Serial Number        0x23  10 1234567890");
	ut_assert_nextline("CRC-32               0xFE   4 0x6B0876AE");
	ut_assert_nextline("Checksum is valid.");
	ut_assert_console_end();

	/* with the chip back as it was, the block is gone again */
	ut_assertok(restore_chip(uts, chip));
	ut_assertok(select_dev(uts, 0));
	ut_assertok(read_chip(uts));
	ut_assertok(run_command("tlv_eeprom", 0));
	ut_assertok(check_empty(uts));

	return 0;
}
CMD_TEST(cmd_test_tlv_eeprom_write, UTF_CONSOLE);
