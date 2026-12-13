// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efi command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <efi.h>
#include <linux/sizes.h>
#include <test/cmd.h>
#include <test/ut.h>

/* attributes which the emulated firmware reports */
#define CACHED		"UC|WC|WT|WB"
#define CACHED_RT	"UC|WC|WT|WB|RT"

/**
 * check_region() - Check one line of the memory map
 *
 * @uts: Test state
 * @type: Expected memory type
 * @start: Expected start address
 * @end: Expected end address
 * @attr: Expected attributes
 * Return: 0 if OK, 1 on failure
 */
static int check_region(struct unit_test_state *uts, const char *type,
			ulong start, ulong end, const char *attr)
{
	ut_assert_nextline("%-23s %016lx-%016lx %s", type, start, end, attr);

	return 0;
}

/* Check that 'efi mem' shows the memory map which the firmware provides */
static int cmd_test_efi_base(struct unit_test_state *uts)
{
	ut_assertok(run_command("efi mem", 0));

	/*
	 * the information table and the memory map come from the heap, so
	 * their addresses depend on the size of the binary
	 */
	ut_assert_nextlinen("EFI table at ");
	ut_assert_nextline("%-23s %-16s %-16s Attributes", "Type", "Start",
			   "End");
	ut_assert_nextlinen("=======");

	ut_assertok(check_region(uts, "BootServicesCode", 0, SZ_1M, CACHED));
	ut_assertok(check_region(uts, "ConventionalMemory", SZ_1M, SZ_4M + SZ_1M,
				 CACHED));
	ut_assertok(check_region(uts, "LoaderCode", SZ_4M + SZ_1M, SZ_4M + SZ_2M
				 + SZ_1M, CACHED));
	ut_assertok(check_region(uts, "LoaderData", SZ_4M + SZ_2M + SZ_1M,
				 SZ_8M + SZ_1M, CACHED));
	ut_assertok(check_region(uts, "ACPIReclaimMemory", SZ_8M + SZ_1M,
				 SZ_8M + SZ_2M, CACHED));
	ut_assertok(check_region(uts, "ACPIMemoryNVS", SZ_8M + SZ_2M,
				 SZ_8M + SZ_2M + SZ_1M, CACHED));
	ut_assertok(check_region(uts, "RuntimeServicesCode",
				 SZ_8M + SZ_2M + SZ_1M, SZ_8M + SZ_4M,
				 CACHED_RT));
	ut_assertok(check_region(uts, "RuntimeServicesData", SZ_8M + SZ_4M,
				 SZ_8M + SZ_4M + SZ_1M, CACHED_RT));
	ut_assertok(check_region(uts, "ReservedMemory", SZ_8M + SZ_4M + SZ_1M,
				 SZ_8M + SZ_4M + SZ_2M, CACHED));
	ut_assertok(check_region(uts, "ConventionalMemory",
				 SZ_8M + SZ_4M + SZ_2M, SZ_16M, CACHED));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efi_base, UTF_CONSOLE);

/* Check that 'efi tables' shows the configuration tables */
static int cmd_test_efi_tables(struct unit_test_state *uts)
{
	ut_assertok(run_command("efi tables", 0));

	ut_assert_nextline("%016lx  8868e871-e4f1-11d3-bc22-0080c73c8881  %s",
			   0x0f010000UL, "ACPI table");
	ut_assert_nextline("%016lx  f2fd1544-9794-4a2c-992e-e5bbcf20e394  %s",
			   0x0f020000UL, "SMBIOS3 table");
	ut_assert_nextline("%016lx  b1b621d5-f19c-41a5-830b-d9152c69aae0  %s",
			   0x0f030000UL, "device tree");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efi_tables, UTF_CONSOLE);

/* Check the sub-commands which only work in the app */
static int cmd_test_efi_app_only(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("efi image", 0));
	ut_assert_nextline("This command is only available in the app");
	ut_assert_nextline("Command 'image' failed: Error 1");
	ut_assert_console_end();

	ut_asserteq(1, run_command("efi memsync", 0));
	ut_assert_nextline("This command is only available in the app");
	ut_assert_nextline("Command 'memsync' failed: Error 1");
	ut_assert_console_end();

	ut_asserteq(1, run_command("efi memsync -v", 0));
	ut_assert_nextline("This command is only available in the app");
	ut_assert_nextline("Command 'memsync' failed: Error 1");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efi_app_only, UTF_CONSOLE);

/**
 * check_usage() - Check that the usage message is shown
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("efi - EFI access");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("efi image            Dump loaded-image info");
	ut_assert_nextline("mem              Dump memory map");
	ut_assert_nextline(
		"memsync [-v]     Sync EFI memory map with DT reserved-memory");
	ut_assert_nextline("tables           Dump tables");
	ut_assert_console_end();

	return 0;
}

/* Check the errors which show the usage message */
static int cmd_test_efi_usage(struct unit_test_state *uts)
{
	/* no sub-command */
	ut_asserteq(1, run_command("efi", 0));
	ut_assertok(check_usage(uts));

	/* an unknown sub-command */
	ut_asserteq(1, run_command("efi bad", 0));
	ut_assertok(check_usage(uts));

	/* a sub-command which takes no arguments */
	ut_asserteq(1, run_command("efi mem extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_efi_usage, UTF_CONSOLE);
