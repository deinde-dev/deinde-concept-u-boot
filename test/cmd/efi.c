// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the efi command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <efi.h>
#include <malloc.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <linux/libfdt.h>
#include <linux/sizes.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* size of the devicetree the memsync tests work on */
#define FDT_SIZE	SZ_4K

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
	/* the emulated app has the boot services these need */
	if (IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return -EAGAIN;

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

/* Check that 'efi image' shows the path of the image EFI loaded */
static int cmd_test_efi_image(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return -EAGAIN;

	ut_assertok(run_command("efi image", 0));
	ut_assert_nextline("Loaded-image path: /sandbox-app.efi");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_efi_image, UTF_CONSOLE);

/**
 * check_added() - Check the line printed when a region joins the devicetree
 *
 * @uts: Test state
 * @name: Expected name of the region, without its 'efi-' prefix
 * @start: Start of the region, as a U-Boot address
 * @size: Size of the region in bytes
 * Return: 0 if OK, 1 on failure
 */
static int check_added(struct unit_test_state *uts, const char *name,
		       ulong start, ulong size)
{
	ulong addr = (ulong)map_sysmem(start, size);

	ut_assert_nextline(
		"added reserved-memory node: efi-%s@%lx (0x%lx - 0x%lx)",
		name, addr, addr, addr + size - 1);

	return 0;
}

/**
 * check_all_added() - Check that each reserved region joins the devicetree
 *
 * The emulated firmware reports five regions which EFI keeps for itself; the
 * rest of its memory map is free for the payload to use.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_all_added(struct unit_test_state *uts)
{
	ut_assertok(check_added(uts, "acpi-reclaim", SZ_8M + SZ_1M, SZ_1M));
	ut_assertok(check_added(uts, "acpi-nvs", SZ_8M + SZ_2M, SZ_1M));
	ut_assertok(check_added(uts, "rt-code", SZ_8M + SZ_2M + SZ_1M, SZ_1M));
	ut_assertok(check_added(uts, "rt-data", SZ_8M + SZ_4M, SZ_1M));
	ut_assertok(check_added(uts, "reserved", SZ_8M + SZ_4M + SZ_1M, SZ_1M));

	return 0;
}

/* Check that 'efi memsync' adds the EFI reserved regions to the devicetree */
static int cmd_test_efi_memsync(struct unit_test_state *uts)
{
	struct fdt_header *old_fdt;
	void *fdt;

	if (!IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return -EAGAIN;

	old_fdt = working_fdt;
	working_fdt = NULL;
	ut_asserteq(1, run_command("efi memsync", 0));
	ut_assert_nextline("No working FDT set");
	ut_assert_nextline("Command 'memsync' failed: Error 1");
	ut_assert_console_end();

	fdt = malloc(FDT_SIZE);
	ut_assertnonnull(fdt);
	ut_assertok(fdt_create_empty_tree(fdt, FDT_SIZE));
	working_fdt = fdt;

	ut_assertok(run_command("efi memsync", 0));
	ut_assertok(check_all_added(uts));
	ut_assert_console_end();

	/* a second run finds every region already covered */
	ut_assertok(run_command("efi memsync", 0));
	ut_assert_console_end();

	working_fdt = old_fdt;
	free(fdt);

	return 0;
}
CMD_TEST(cmd_test_efi_memsync, UTF_CONSOLE);

/**
 * check_reserved() - Check one line of the reserved-memory listing
 *
 * @uts: Test state
 * @id: Expected ID of the region in the listing
 * @name: Expected name of the region, without its 'efi-' prefix
 * @start: Start of the region, as a U-Boot address
 * @size: Size of the region in bytes
 * Return: 0 if OK, 1 on failure
 */
static int check_reserved(struct unit_test_state *uts, int id,
			  const char *name, ulong start, ulong size)
{
	char node_name[32];
	ulong addr;

	addr = (ulong)map_sysmem(start, size);
	snprintf(node_name, sizeof(node_name), "efi-%s@%lx", name, addr);
	ut_assert_nextline("%-4d %-20s %-16lx %-16lx", id, node_name, addr,
			   size);

	return 0;
}

/* Check the report which 'efi memsync -v' shows */
static int cmd_test_efi_memsync_verbose(struct unit_test_state *uts)
{
	struct fdt_header *old_fdt;
	void *fdt;
	int node;

	if (!IS_ENABLED(CONFIG_EFI_CLIENT_BOOT_SERVICES))
		return -EAGAIN;

	/*
	 * Use a single cell for the address and the size, as sandbox's own
	 * devicetree does, so that the listing shows what the command wrote
	 */
	fdt = malloc(FDT_SIZE);
	ut_assertnonnull(fdt);
	ut_assertok(fdt_create_empty_tree(fdt, FDT_SIZE));
	node = fdt_add_subnode(fdt, 0, "reserved-memory");
	ut_assert(node > 0);
	ut_assertok(fdt_setprop_u32(fdt, node, "#address-cells", 1));
	ut_assertok(fdt_setprop_u32(fdt, node, "#size-cells", 1));

	old_fdt = working_fdt;
	working_fdt = fdt;

	ut_assertok(run_command("efi memsync -v", 0));
	ut_assert_nextline("Comparing EFI memory-map with reserved-memory");
	ut_assert_nextline("EFI Memory Map Analysis:");
	ut_assert_nextline("%-4s %-18s %-16s %-16s %s", "ID", "Type", "Start",
			   "End", "In DT?");
	ut_assert_nextlinen("-------");

	/*
	 * each region is reported as missing and then added, so the analysis
	 * line and the 'added' line come in pairs
	 */
	ut_assert_skip_to_line("Regions added: 5");

	ut_assert_nextline("%-4s %-20s %-16s %-16s", "ID", "Name", "Start",
			   "Size");
	ut_assert_nextlinen("-------");
	ut_assertok(check_reserved(uts, 0, "reserved", SZ_8M + SZ_4M + SZ_1M,
				   SZ_1M));
	ut_assertok(check_reserved(uts, 1, "rt-data", SZ_8M + SZ_4M, SZ_1M));
	ut_assertok(check_reserved(uts, 2, "rt-code", SZ_8M + SZ_2M + SZ_1M,
				   SZ_1M));
	ut_assertok(check_reserved(uts, 3, "acpi-nvs", SZ_8M + SZ_2M, SZ_1M));
	ut_assertok(check_reserved(uts, 4, "acpi-reclaim", SZ_8M + SZ_1M,
				   SZ_1M));
	ut_assert_console_end();

	working_fdt = old_fdt;
	free(fdt);

	return 0;
}
CMD_TEST(cmd_test_efi_memsync_verbose, UTF_CONSOLE);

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
