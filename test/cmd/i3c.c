// SPDX-License-Identifier: GPL-2.0
/*
 * Copyright (C) 2025 Altera Corporation <www.altera.com>
 */

#include <dm.h>
#include <dm/test.h>
#include <test/test.h>
#include <test/ut.h>

/* Address used for the data the read and write sub-commands move */
#define I3C_DATA_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x2000)

/* Check the usage message, which every bad argument shows */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("i3c - access the system i3c");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(
		"i3c write <mem_addr> <length> <device_number> - write from memory to device");
	ut_assert_nextline(
		"i3c read <mem_addr> <length> <device_number> - read from device to memory");
	ut_assert_nextline("i3c device_list - List valid target devices");
	ut_assert_nextline("i3c <host_controller> - Select i3c controller");
	ut_assert_nextline("i3c list - List all available i3c controllers");
	ut_assert_nextline("i3c current - Show current i3c controller");
	ut_assert_console_end();

	return 0;
}

/*
 * Basic test for probing i3c controller with invalid name
 *
 * The command remembers the controller it has selected in a static, so this
 * test must be the first of the i3c command tests to run: it is the only one
 * which sees no controller selected.
 */
static int dm_test_i3c_cmd_probe_invalid_master(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("i3c any", 0));
	ut_assert_nextline("i3c0 (i3c_sandbox)");
	ut_assert_nextline("i3c1 (i3c_sandbox)");
	ut_assert_nextline("i3c: Host controller not initialized: any");
	ut_assert_console_end();

	/* without a controller the sub-commands which need one refuse to run */
	ut_asserteq(1, run_command("i3c device_list", 0));
	ut_assert_nextline("i3c: No I3C controller selected");
	ut_assert_console_end();

	ut_asserteq(1, run_commandf("i3c read %lx 4 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: No I3C controller selected");
	ut_assert_console_end();

	ut_asserteq(1, run_commandf("i3c write %lx 4 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: No I3C controller selected");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_i3c_cmd_probe_invalid_master, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_DM);

/* Basic test of the i3c controller for valid name as per test DT */
static int dm_test_i3c_cmd_probe_valid_master(struct unit_test_state *uts)
{
	ut_asserteq(0, run_command("i3c i3c0", 0));
	ut_assert_nextline("i3c: Current controller: i3c0");
	ut_assert_console_end();

	ut_asserteq(0, run_command("i3c current", 0));
	ut_assert_nextline("i3c: Current controller: i3c0");
	ut_assert_console_end();

	ut_asserteq(0, run_command("i3c i3c1", 0));
	ut_assert_nextline("i3c: Current controller: i3c1");
	ut_assert_console_end();

	ut_asserteq(0, run_command("i3c current", 0));
	ut_assert_nextline("i3c: Current controller: i3c1");
	ut_assert_console_end();

	ut_asserteq(0, run_command("i3c list", 0));
	ut_assert_nextline("i3c0 (i3c_sandbox)");
	ut_assert_nextline("i3c1 (i3c_sandbox)");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_i3c_cmd_probe_valid_master, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_DM);

/* Test moving data to and from a device, and listing the devices */
static int dm_test_i3c_cmd_rw(struct unit_test_state *uts)
{
	/*
	 * Select a controller of this test's own driver-model state: the one
	 * an earlier test selected is gone by now
	 */
	ut_assertok(run_command("i3c i3c0", 0));
	ut_assert_nextline("i3c: Current controller: i3c0");
	ut_assert_console_end();

	/* an unknown name keeps the controller which is already selected */
	ut_assertok(run_command("i3c nosuch", 0));
	ut_assert_console_end();

	ut_assertok(run_commandf("mw %lx 11223344 1", (ulong)I3C_DATA_ADDR));
	ut_assertok(run_commandf("i3c write %lx 4 0", (ulong)I3C_DATA_ADDR));
	ut_assert_console_end();

	/*
	 * The sandbox controller leaves the buffer as it finds it, so only the
	 * format of the dump can be checked, not the data in it
	 */
	ut_assertok(run_commandf("i3c read %lx 4 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextlinen("i3c read: 00000000: ");
	ut_assert_console_end();

	/*
	 * The device list comes from the DesignWare controller's private data,
	 * which the sandbox controller does not have
	 */
	ut_asserteq(1, run_command("i3c device_list", 0));
	ut_assert_nextline("i3c: No controller active");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_i3c_cmd_rw, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_DM);

/* Test the arguments the command refuses */
static int dm_test_i3c_cmd_usage(struct unit_test_state *uts)
{
	ut_assertok(run_command("i3c i3c0", 0));
	ut_assert_nextline("i3c: Current controller: i3c0");
	ut_assert_console_end();

	/* the command needs a sub-command */
	ut_asserteq(1, run_command("i3c", 0));
	ut_assertok(check_usage(uts));

	/* read and write need three arguments each */
	ut_asserteq(1, run_commandf("i3c write %lx 4", (ulong)I3C_DATA_ADDR));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("i3c read %lx 4", (ulong)I3C_DATA_ADDR));
	ut_assertok(check_usage(uts));

	/* and no more than three, since the command takes four arguments */
	ut_asserteq(1, run_commandf("i3c read %lx 4 0 0",
				    (ulong)I3C_DATA_ADDR));
	ut_assertok(check_usage(uts));

	/* a write is limited to the four bytes which fit in one transfer */
	ut_asserteq(1, run_commandf("i3c write %lx 0 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: Length must be between 1 and 4");
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("i3c write %lx 5 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: Length must be between 1 and 4");
	ut_assertok(check_usage(uts));

	/* a read must ask for something */
	ut_asserteq(1, run_commandf("i3c read %lx 0 0", (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: Read length must be greater than 0");
	ut_assertok(check_usage(uts));

	/* the device number is a byte */
	ut_asserteq(1, run_commandf("i3c write %lx 4 100",
				    (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: Device number 0x100 exceeds valid u8 range");
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_commandf("i3c read %lx 4 100",
				    (ulong)I3C_DATA_ADDR));
	ut_assert_nextline("i3c: Device number 0x100 exceeds valid u8 range");
	ut_assertok(check_usage(uts));

	return 0;
}
DM_TEST(dm_test_i3c_cmd_usage, UTF_SCAN_PDATA | UTF_SCAN_FDT | UTF_DM);
