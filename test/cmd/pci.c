// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the pci command
 *
 * Copyright 2026 Simon Glass
 */

#include <command.h>
#include <console.h>
#include <test/cmd.h>
#include <test/ut.h>

/* the two BARs of the swap-case device, as 'pci bar' shows them */
#define BAR0_LINE " 0   0x0000000020000000  0x0000000000000010  32     I/O"
#define BAR1_LINE " 1   0x0000000010100200  0x0000000000000100  32     MEM"

/*
 * Test listing all buses. Sandbox's buses are not numbered contiguously:
 * pci4 is bus 0x10, with a bridge to bus 0x11, the bridge on pci2 is bus
 * 0x20 and pci5's two bridges are 0x21 and 0x22. They are listed in order,
 * although the bridge on pci2 is bound before pci3 and pci4
 */
static int cmd_test_pci_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("pci", 0));
	ut_assert_nextline("BusDevFun  VendorId   DeviceId   Device Class       Sub-Class");
	ut_assert_nextlinen("_____");
	ut_assert_skip_to_line("03.00.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_nextline("05.01.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_nextline("05.02.00   0x1234     0x5675     Bridge device           0x04");
	ut_assert_nextline("10.00.00   0x1234     0x5675     Bridge device           0x04");
	ut_assert_nextline("11.00.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_nextline("20.00.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_nextline("21.00.00   0x1234     0x5675     Bridge device           0x04");
	ut_assert_nextline("22.00.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_console_end();

	/* the regions of each controller, but not of the bridges */
	ut_assertok(run_command("pci regions", 0));
	ut_assert_nextline("Buses 00-00");
	ut_assert_skip_to_line("Buses 03-03");
	ut_assert_skip_to_line("Buses 10-11");
	ut_assert_nextlinen("#   Bus start");
	ut_assert_nextlinen("0   0x00000000a0000000 0x00000000a0000000 0x0000000001000000  mem");
	ut_assert_nextlinen("1   0x00000000a1000000 0x00000000a1000000 0x0000000000010000  io");
	ut_assert_nextlinen("2   ");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_base, UTF_CONSOLE);

/* Test listing a single bus, with and without the device headers */
static int cmd_test_pci_bus(struct unit_test_state *uts)
{
	ut_assertok(run_command("pci 0", 0));
	ut_assert_nextline("Scanning PCI devices on bus 0");
	ut_assert_nextline("BusDevFun  VendorId   DeviceId   Device Class       Sub-Class");
	ut_assert_nextlinen("_____");
	ut_assert_nextline("00.00.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_skip_to_line("00.1f.00   0x1234     0x5678     Simple comm. controller 0x00");
	ut_assert_console_end();

	/* the long listing shows each device's header instead */
	ut_assertok(run_command("pci 0 long", 0));
	ut_assert_nextline("Scanning PCI devices on bus 0");
	ut_assert_nextline_empty();
	ut_assert_nextline("Found PCI device 00.00.00:");
	ut_assert_nextline("  vendor ID =                   0x1234");
	ut_assert_skip_to_line("Found PCI device 00.1f.00:");
	ut_assert_skip_to_line("  max Latency =                 0xff");
	ut_assert_console_end();

	/* enumerating the buses again says nothing */
	ut_assertok(run_command("pci enum", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_bus, UTF_CONSOLE);

/* Test showing the header and the BARs of a device */
static int cmd_test_pci_header(struct unit_test_state *uts)
{
	ut_assertok(run_command("pci header 0.1f.0", 0));
	ut_assert_nextline("  vendor ID =                   0x1234");
	ut_assert_nextline("  device ID =                   0x5678");
	ut_assert_nextline("  command register ID =         0x0007");
	ut_assert_skip_to_line("  class code =                  0x07 (Simple comm. controller)");
	ut_assert_skip_to_line("  base address 0 =              0x20000009");
	ut_assert_nextline("  base address 1 =              0x10100200");
	ut_assert_skip_to_line("  max Latency =                 0xff");
	ut_assert_console_end();

	ut_assertok(run_command("pci bar 0.1f.0", 0));
	ut_assert_nextline("ID   Base                Size                Width  Type");
	ut_assert_nextlinen("-----");
	ut_assert_nextline(BAR0_LINE "   Prefetchable");
	ut_assert_nextlinen(BAR1_LINE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_header, UTF_CONSOLE);

/* Test 'pci intr' on the swap-case device, which has MSI-X but no INTx */
static int cmd_test_pci_intr(struct unit_test_state *uts)
{
	ut_assertok(run_command("pci intr 0.1f.0", 0));
	ut_assert_nextline("INTx: pin - line 255");
	ut_assert_nextline("MSI-X: disabled, 1 entries, table BAR1+0, PBA BAR1+800");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_intr, UTF_CONSOLE);

/* Test displaying and writing configuration space */
static int cmd_test_pci_cfg(struct unit_test_state *uts)
{
	/* a longword at a time is the default */
	ut_assertok(run_command("pci display 0.1f.0 0 2", 0));
	ut_assert_nextline("00000000: 00001234 00000007");
	ut_assert_console_end();

	/* the emulator reports the vendor ID whatever the access size */
	ut_assertok(run_command("pci display.w 0.1f.0 0 4", 0));
	ut_assert_nextline("00000000: 1234 5678 0007 ffff");
	ut_assert_console_end();

	ut_assertok(run_command("pci display.b 0.1f.0 0 4", 0));
	ut_assert_nextline("00000000: 1234 ff 5678 ff");
	ut_assert_console_end();

	/* with no count, the standard 64 bytes of header are shown */
	ut_assertok(run_command("pci display.l 0.1f.0", 0));
	ut_assert_nextlinen("00000000: ");
	ut_assert_nextlinen("00000010: ");
	ut_assert_nextlinen("00000020: ");
	ut_assert_nextlinen("00000030: ");
	ut_assert_console_end();

	/*
	 * Write to the command register, which the sandbox device keeps, then
	 * put back the value which enumeration left there
	 */
	ut_assertok(run_command("pci write.w 0.1f.0 4 5", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pci display.w 0.1f.0 4 1", 0));
	ut_assert_nextline("00000004: 0005");
	ut_assertok(run_command("pci write.w 0.1f.0 4 7", 0));
	ut_assertok(run_command("pci display.w 0.1f.0 4 1", 0));
	ut_assert_nextline("00000004: 0007");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_cfg, UTF_CONSOLE);

/*
 * Test modifying configuration space. Pressing <CR> leaves the value alone;
 * 'modify' then moves on by the access size and 'next' stays where it is. A
 * value which is not a number ends the command
 */
static int cmd_test_pci_modify(struct unit_test_state *uts)
{
	/* the ROM address and the capability pointer, which are read-only */
	console_in_puts("\nq\n");
	ut_assertok(run_command("pci modify.l 0.1f.0 30", 0));
	ut_assert_nextline("00000030: 00000000 ? ");
	ut_assert_nextline("00000034: 00000050 ? q");
	ut_assert_console_end();

	/* a byte at a time moves on by one */
	console_in_puts("\nq\n");
	ut_assertok(run_command("pci modify.b 0.1f.0 30", 0));
	ut_assert_nextline("00000030: 00 ? ");
	ut_assert_nextline("00000031: ff ? q");
	ut_assert_console_end();

	/* 'next' asks about the same address again */
	console_in_puts("\nq\n");
	ut_assertok(run_command("pci next.l 0.1f.0 30", 0));
	ut_assert_nextline("00000030: 00000000 ? ");
	ut_assert_nextline("00000030: 00000000 ? q");
	ut_assert_console_end();

	/* a value which is a number is written, as the doc page shows */
	console_in_puts("5\n\nq\n");
	ut_assertok(run_command("pci modify.w 0.1f.0 4", 0));
	ut_assert_nextline("00000004: 0007 ? 5");
	ut_assert_nextline("00000006: ffff ? ");
	ut_assert_nextline("00000008: ffff ? q");
	ut_assert_console_end();

	/* put the command register back as enumeration left it */
	ut_assertok(run_command("pci write.w 0.1f.0 4 7", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_modify, UTF_CONSOLE);

/* Test the error paths */
static int cmd_test_pci_missing(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("pci 7f", 0));
	ut_assert_nextline("No such bus");
	ut_assert_console_end();

	ut_asserteq(1, run_command("pci header 0.1d.0", 0));
	ut_assert_nextline("No such device");
	ut_assert_console_end();

	/* an address beyond the 4KB of configuration space */
	ut_asserteq(1, run_command("pci display.b 0.1f.0 1000", 0));
	ut_assert_console_end();

	/* these sub-commands all need a device */
	ut_asserteq(1, run_command("pci header", 0));
	ut_assert_nextline("pci - list and access PCI Configuration Space");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_line("    - write to CFG address");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_pci_missing, UTF_CONSOLE);
