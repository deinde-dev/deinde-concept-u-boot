// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the adtimg command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <dt_table.h>
#include <env.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <linux/libfdt.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* address where the tests build their DT image */
#define IMG_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x2000)

/* layout of that image: sizes and offsets in bytes */
#define HDR_SIZE	32
#define ENTRY_SIZE	32
#define ENTRY_COUNT	2
#define FDT_SIZE	0x200
#define FDT0_OFFSET	0x100
#define FDT1_OFFSET	(FDT0_OFFSET + FDT_SIZE)
#define IMG_SIZE	(FDT1_OFFSET + FDT_SIZE)

/* second image, used to check that a bad header is rejected */
#define BAD_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x3000)

/* environment variables which the tests ask the command to set */
#define AVAR		"adtimg_test_addr"
#define SVAR		"adtimg_test_size"

/* first line of the usage message */
#define USAGE_TOP	"adtimg - manipulate dtb/dtbo Android image"

/**
 * build_image() - write a DT image into sandbox memory
 *
 * The image holds ENTRY_COUNT entries, each pointing at an empty device tree
 * with a compatible string of its own, so that 'adtimg dump' has something to
 * report for every field.
 *
 * @uts: Test state
 * @addr: Address to write the image to
 * @magic: Value for the header's magic field
 * Return: 0 if OK, -ve on error
 */
static int build_image(struct unit_test_state *uts, ulong addr, u32 magic)
{
	struct dt_table_header *hdr;
	void *buf;
	int i;

	ut_asserteq(HDR_SIZE, sizeof(struct dt_table_header));
	ut_asserteq(ENTRY_SIZE, sizeof(struct dt_table_entry));

	buf = map_sysmem(addr, IMG_SIZE);
	memset(buf, '\0', IMG_SIZE);

	hdr = buf;
	hdr->magic = cpu_to_fdt32(magic);
	hdr->total_size = cpu_to_fdt32(IMG_SIZE);
	hdr->header_size = cpu_to_fdt32(HDR_SIZE);
	hdr->dt_entry_size = cpu_to_fdt32(ENTRY_SIZE);
	hdr->dt_entry_count = cpu_to_fdt32(ENTRY_COUNT);
	hdr->dt_entries_offset = cpu_to_fdt32(HDR_SIZE);
	hdr->page_size = cpu_to_fdt32(DT_TABLE_DEFAULT_PAGE_SIZE);
	hdr->version = cpu_to_fdt32(DT_TABLE_DEFAULT_VERSION);

	for (i = 0; i < ENTRY_COUNT; i++) {
		struct dt_table_entry *entry;
		char compat[20];
		void *fdt;

		entry = buf + HDR_SIZE + i * ENTRY_SIZE;
		entry->dt_size = cpu_to_fdt32(FDT_SIZE);
		entry->dt_offset = cpu_to_fdt32(FDT0_OFFSET + i * FDT_SIZE);
		entry->id = cpu_to_fdt32(i + 1);

		fdt = buf + FDT0_OFFSET + i * FDT_SIZE;
		ut_assertok(fdt_create_empty_tree(fdt, FDT_SIZE));
		snprintf(compat, sizeof(compat), "sandbox,adtimg-%d", i);
		ut_assertok(fdt_setprop_string(fdt, 0, "compatible", compat));
	}
	unmap_sysmem(buf);

	return 0;
}

/**
 * tidy_up() - put the state the tests change back as it was
 *
 * The command keeps the image address in a static, so clear it, along with
 * the two environment variables the tests ask it to set.
 *
 * @uts: Test state
 * Return: 0 if OK, -ve on error
 */
static int tidy_up(struct unit_test_state *uts)
{
	ut_assertok(run_command("adtimg addr 0", 0));
	ut_assertok(env_set(AVAR, NULL));
	ut_assertok(env_set(SVAR, NULL));
	ut_assert_console_end();

	return 0;
}

/* Check 'adtimg addr' and 'adtimg dump' */
static int cmd_test_adtimg_base(struct unit_test_state *uts)
{
	int i;

	if (gd->ram_base > IMG_ADDR)
		return -EAGAIN;
	ut_assertok(build_image(uts, IMG_ADDR, DT_TABLE_MAGIC));

	ut_assertok(run_commandf("adtimg addr %lx", (ulong)IMG_ADDR));
	ut_assert_console_end();

	ut_assertok(run_command("adtimg dump", 0));
	ut_assert_nextline("dt_table_header:");
	ut_assert_nextline("               magic = %08x", DT_TABLE_MAGIC);
	ut_assert_nextline("          total_size = %d", IMG_SIZE);
	ut_assert_nextline("         header_size = %d", HDR_SIZE);
	ut_assert_nextline("       dt_entry_size = %d", ENTRY_SIZE);
	ut_assert_nextline("      dt_entry_count = %d", ENTRY_COUNT);
	ut_assert_nextline("   dt_entries_offset = %d", HDR_SIZE);
	ut_assert_nextline("           page_size = %d",
			   DT_TABLE_DEFAULT_PAGE_SIZE);
	ut_assert_nextline("             version = %d",
			   DT_TABLE_DEFAULT_VERSION);

	for (i = 0; i < ENTRY_COUNT; i++) {
		int j;

		ut_assert_nextline("dt_table_entry[%d]:", i);
		ut_assert_nextline("             dt_size = %d", FDT_SIZE);
		ut_assert_nextline("           dt_offset = %d",
				   FDT0_OFFSET + i * FDT_SIZE);
		ut_assert_nextline("                  id = %08x", i + 1);
		ut_assert_nextline("                 rev = 00000000");
		for (j = 0; j < 4; j++)
			ut_assert_nextline("           custom[%d] = 00000000",
					   j);
		ut_assert_nextline("           (FDT)size = %d", FDT_SIZE);
		ut_assert_nextline("     (FDT)compatible = sandbox,adtimg-%d",
				   i);
	}
	ut_assert_console_end();

	ut_assertok(tidy_up(uts));

	return 0;
}
CMD_TEST(cmd_test_adtimg_base, UTF_CONSOLE);

/* Check the three forms of 'adtimg get dt' */
static int cmd_test_adtimg_get(struct unit_test_state *uts)
{
	if (gd->ram_base > IMG_ADDR)
		return -EAGAIN;
	ut_assertok(build_image(uts, IMG_ADDR, DT_TABLE_MAGIC));
	ut_assertok(run_commandf("adtimg addr %lx", (ulong)IMG_ADDR));

	/* with no variable named, both values are printed */
	ut_assertok(run_command("adtimg get dt --index=0", 0));
	ut_assert_nextline("0x%lx, 0x%x (%d)",
			   (ulong)IMG_ADDR + FDT0_OFFSET, FDT_SIZE, FDT_SIZE);
	ut_assert_console_end();

	/* the index can be given in hex as well */
	ut_assertok(run_command("adtimg get dt --index=0x1", 0));
	ut_assert_nextline("0x%lx, 0x%x (%d)",
			   (ulong)IMG_ADDR + FDT1_OFFSET, FDT_SIZE, FDT_SIZE);
	ut_assert_console_end();

	/* with one variable, the address is stored and the size printed */
	ut_assertok(run_commandf("adtimg get dt --index=1 %s", AVAR));
	ut_assert_nextline("0x%x (%d)", FDT_SIZE, FDT_SIZE);
	ut_asserteq((ulong)IMG_ADDR + FDT1_OFFSET, env_get_hex(AVAR, 0));
	ut_assert_console_end();

	/* with two, both are stored and nothing is printed */
	ut_assertok(env_set(AVAR, NULL));
	ut_assertok(run_commandf("adtimg get dt --index=0 %s %s", AVAR, SVAR));
	ut_asserteq((ulong)IMG_ADDR + FDT0_OFFSET, env_get_hex(AVAR, 0));
	ut_asserteq(FDT_SIZE, env_get_hex(SVAR, 0));
	ut_assert_console_end();

	ut_assertok(tidy_up(uts));

	return 0;
}
CMD_TEST(cmd_test_adtimg_get, UTF_CONSOLE);

/* Check the command lines which show the usage message */
static int cmd_test_adtimg_usage(struct unit_test_state *uts)
{
	static const char *const cmds[] = {
		"adtimg",
		"adtimg bogus",
		"adtimg addr",
		"adtimg addr 100 200",
		"adtimg dump extra",

		/*
		 * an argument starting with '-' is refused by the command
		 * framework, since neither the command nor any of its
		 * sub-commands takes an option there
		 */
		"adtimg -i",
		"adtimg addr -5",
		"adtimg get --index=0",
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(cmds); i++) {
		ut_asserteq(1, run_command(cmds[i], 0));
		ut_assert_nextline(USAGE_TOP);
		ut_assert_nextline_empty();
		ut_assert_nextline("Usage:");
		ut_assert_skip_to_line("  - <svar>: variable name to contain DT size (hex)");
		ut_assert_console_end();
	}

	return 0;
}
CMD_TEST(cmd_test_adtimg_usage, UTF_CONSOLE);

/* Check the error paths */
static int cmd_test_adtimg_err(struct unit_test_state *uts)
{
	if (gd->ram_base > IMG_ADDR)
		return -EAGAIN;

	/* nothing works until the address is set */
	ut_assertok(run_command("adtimg addr 0", 0));
	ut_asserteq(1, run_command("adtimg dump", 0));
	ut_assert_nextline("Error: Please, call 'adtimg addr <addr>'. Aborting!");
	ut_assert_console_end();

	/* the address must be a hex number */
	ut_asserteq(1, run_command("adtimg addr 12zz", 0));
	ut_assert_nextline("Error: Wrong image address '12zz'");
	ut_assert_console_end();

	/* an image without the table magic is refused */
	ut_assertok(build_image(uts, BAD_ADDR, DT_TABLE_MAGIC + 1));
	ut_assertok(run_commandf("adtimg addr %lx", (ulong)BAD_ADDR));
	ut_asserteq(1, run_command("adtimg dump", 0));
	ut_assert_nextline("Error: Invalid image header at 0x%lx",
			   (ulong)BAD_ADDR);
	ut_assert_console_end();

	ut_assertok(build_image(uts, IMG_ADDR, DT_TABLE_MAGIC));
	ut_assertok(run_commandf("adtimg addr %lx", (ulong)IMG_ADDR));

	/* 'get' needs a sub-command of its own, and only 'dt' exists */
	ut_asserteq(1, run_command("adtimg get", 0));
	ut_assert_nextline("Error: No arguments passed to 'get'");
	ut_assert_console_end();

	ut_asserteq(1, run_command("adtimg get fdt", 0));
	ut_assert_nextline("Error: Wrong argument 'fdt'");
	ut_assert_console_end();

	/* 'get dt' takes --index and nothing else */
	ut_asserteq(1, run_command("adtimg get dt", 0));
	ut_assert_nextline("Error: No options passed to 'dt'");
	ut_assert_console_end();

	ut_asserteq(1, run_command("adtimg get dt --idx=0", 0));
	ut_assert_nextline("Error: Option '--idx=0' not supported");
	ut_assert_console_end();

	ut_asserteq(1, run_command("adtimg get dt --index", 0));
	ut_assert_nextline("Error: Option '--index' not followed by '='");
	ut_assert_console_end();

	ut_asserteq(1, run_command("adtimg get dt --index=", 0));
	ut_assert_nextline("Error: Option '--index=' not followed by value");
	ut_assert_console_end();

	ut_asserteq(1, run_command("adtimg get dt --index=1x", 0));
	ut_assert_nextline("Error: Wrong integer value '--index=1x'");
	ut_assert_console_end();

	/* the index must name an entry which the image has */
	ut_asserteq(1, run_commandf("adtimg get dt --index=%d", ENTRY_COUNT));
	ut_assert_nextline("Error: index >= dt_entry_count (%d >= %d)",
			   ENTRY_COUNT, ENTRY_COUNT);
	ut_assert_console_end();

	/* at most two variable names may follow the option */
	ut_asserteq(1, run_commandf("adtimg get dt --index=0 %s %s extra",
				    AVAR, SVAR));
	ut_assert_nextline("Error: Unexpected argument 'extra'");
	ut_asserteq(0, env_get_hex(AVAR, 0));
	ut_assert_console_end();

	ut_assertok(tidy_up(uts));

	return 0;
}
CMD_TEST(cmd_test_adtimg_err, UTF_CONSOLE);
