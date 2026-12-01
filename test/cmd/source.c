// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the source command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <errno.h>
#include <image.h>
#include <mapmem.h>
#include <vfs.h>
#include <u-boot/crc.h>
#include <asm/global_data.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* where the tests put a script image, clear of the region other tests use */
#define SCRIPT_ADDR	(CONFIG_SYS_LOAD_ADDR + 0x2000)

/* the script which most of the tests run, and the line it prints */
#define SCRIPT		"echo source test ran"
#define SCRIPT_LINE	"source test ran"

/* a script whose last command fails, to show which status the command gives */
#define SCRIPT_FAIL	SCRIPT "\nfalse"

/* path in the virtual filesystem which the VFS tests write the script to */
#define VFS_PATH	"/source_test"

/* the message the command shows when it cannot read the image */
#define BAD_FORMAT	"Wrong image format for \"source\" command"

/**
 * make_script() - Write a legacy script image into memory
 *
 * A script image holds a table of component sizes, which for a script is the
 * length of the script followed by a zero, then the text of the script.
 *
 * @uts: Test state
 * @addr: Address to write the image to
 * @script: Text of the script, without a terminator
 * Return: 0 if OK, 1 on failure
 */
static int make_script(struct unit_test_state *uts, ulong addr,
		       const char *script)
{
	uint len = strlen(script);
	uint size = 2 * sizeof(u32) + len;
	struct legacy_img_hdr *hdr;
	u32 *sizes;

	hdr = map_sysmem(addr, sizeof(*hdr) + size);
	memset(hdr, '\0', sizeof(*hdr));

	sizes = (u32 *)(hdr + 1);
	sizes[0] = cpu_to_uimage(len);
	sizes[1] = 0;
	memcpy(sizes + 2, script, len);

	image_set_magic(hdr, IH_MAGIC);
	image_set_size(hdr, size);
	image_set_load(hdr, addr);
	image_set_ep(hdr, addr);
	image_set_dcrc(hdr, crc32(0, (u8 *)sizes, size));
	image_set_os(hdr, IH_OS_U_BOOT);
	image_set_arch(hdr, IH_ARCH_DEFAULT);
	image_set_type(hdr, IH_TYPE_SCRIPT);
	image_set_comp(hdr, IH_COMP_NONE);
	image_set_name(hdr, "source test");

	/* the header CRC covers the header with its own CRC field left zero */
	image_set_hcrc(hdr, crc32(0, (u8 *)hdr, sizeof(*hdr)));
	unmap_sysmem(hdr);

	return 0;
}

/**
 * check_usage() - Check the usage message which the command shows
 *
 * The synopsis and the help text both depend on CONFIG_FIT, since a FIT image
 * is the only format which has a subimage or a configuration to name.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("source - run script from memory");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		if (IS_ENABLED(CONFIG_FIT)) {
			ut_assert_nextline(
				"source [<addr>][:[<image>]|#[<config>]]");
			ut_assert_nextline("\t- Run script starting at addr");
			ut_assert_nextline(
				"\t- A FIT config name or subimage name may be specified with : or #");
			ut_assert_nextline(
				"\t  (like bootm). If the image or config name is omitted, the");
			ut_assert_nextline("\t  default is used.");
		} else {
			ut_assert_nextline("source [<addr>]");
			ut_assert_nextline("\t- Run script starting at addr");
		}
	}
	ut_assert_console_end();

	return 0;
}

/* Test running a script image at an address given on the command line */
static int cmd_test_source_base(struct unit_test_state *uts)
{
	ulong addr = SCRIPT_ADDR;

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT) ||
	    !IS_ENABLED(CONFIG_CMD_ECHO))
		return -EAGAIN;

	/* a board whose memory starts above the load address has none here */
	if (gd->ram_base > addr)
		return -EAGAIN;

	ut_assertok(make_script(uts, addr, SCRIPT));

	ut_assertok(run_commandf("source %lx", addr));
	ut_assert_nextline("## Executing script at %08lx", addr);
	ut_assert_nextline(SCRIPT_LINE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_source_base, UTF_CONSOLE);

/* Test that the command falls back on the default load address */
static int cmd_test_source_default(struct unit_test_state *uts)
{
	ulong addr = CONFIG_SYS_LOAD_ADDR;

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT) ||
	    !IS_ENABLED(CONFIG_CMD_ECHO))
		return -EAGAIN;

	if (gd->ram_base > addr)
		return -EAGAIN;

	ut_assertok(make_script(uts, addr, SCRIPT));

	ut_assertok(run_command("source", 0));
	ut_assert_nextline("## Executing script at %08lx", addr);
	ut_assert_nextline(SCRIPT_LINE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_source_default, UTF_CONSOLE);

/* Test that the command gives the status of the last command in the script */
static int cmd_test_source_status(struct unit_test_state *uts)
{
	ulong addr = SCRIPT_ADDR;

	/* the false command comes with the hush shell */
	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT) ||
	    !IS_ENABLED(CONFIG_CMD_ECHO) || !IS_ENABLED(CONFIG_HUSH_PARSER))
		return -EAGAIN;

	if (gd->ram_base > addr)
		return -EAGAIN;

	ut_assertok(make_script(uts, addr, SCRIPT_FAIL));

	ut_asserteq(1, run_commandf("source %lx", addr));
	ut_assert_nextline("## Executing script at %08lx", addr);
	ut_assert_nextline(SCRIPT_LINE);
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_source_status, UTF_CONSOLE);

/* Test the errors which the command reports for a bad image */
static int cmd_test_source_bad(struct unit_test_state *uts)
{
	ulong addr = SCRIPT_ADDR;
	void *ptr;

	if (gd->ram_base > addr)
		return -EAGAIN;

	/* memory holding no image at all */
	ptr = map_sysmem(addr, sizeof(struct legacy_img_hdr));
	memset(ptr, '\0', sizeof(struct legacy_img_hdr));
	unmap_sysmem(ptr);

	ut_asserteq(1, run_commandf("source %lx", addr));
	ut_assert_nextline("## Executing script at %08lx", addr);
	ut_assert_nextline(BAD_FORMAT);
	ut_assert_console_end();

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return 0;

	/* an image of the wrong type */
	ut_assertok(make_script(uts, addr, SCRIPT));
	ptr = map_sysmem(addr, sizeof(struct legacy_img_hdr));
	image_set_type((struct legacy_img_hdr *)ptr, IH_TYPE_KERNEL);
	image_set_hcrc((struct legacy_img_hdr *)ptr, 0);
	image_set_hcrc((struct legacy_img_hdr *)ptr,
		       crc32(0, ptr, sizeof(struct legacy_img_hdr)));
	unmap_sysmem(ptr);

	ut_asserteq(1, run_commandf("source %lx", addr));
	ut_assert_nextline("## Executing script at %08lx", addr);
	ut_assert_nextline("Bad image type");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_source_bad, UTF_CONSOLE);

/* Test that the command shows its usage message */
static int cmd_test_source_usage(struct unit_test_state *uts)
{
	/* the address is the only argument the command takes */
	ut_asserteq(1, run_command("source 100 200", 0));
	ut_assertok(check_usage(uts));

	/* the command has no options, so one is refused before it runs */
	ut_asserteq(1, run_command("source -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_source_usage, UTF_CONSOLE);

/* Test running a script held in a file of the virtual filesystem */
static int cmd_test_source_vfs(struct unit_test_state *uts)
{
	const char *script = SCRIPT;
	uint len = strlen(script);
	ulong addr = SCRIPT_ADDR;
	void *ptr;

	if (!IS_ENABLED(CONFIG_VFS) || !IS_ENABLED(CONFIG_CMD_VFS) ||
	    !IS_ENABLED(CONFIG_CMD_ECHO))
		return -EAGAIN;

	if (gd->ram_base > addr)
		return -EAGAIN;

	ut_assertok(vfs_init());

	/* write the text of the script to a file in the root filesystem */
	ptr = map_sysmem(addr, len);
	memcpy(ptr, script, len);
	unmap_sysmem(ptr);
	ut_assertok(run_commandf("save %lx " VFS_PATH " %x", addr, len));
	ut_assert_nextline("%d bytes written", len);
	ut_assert_console_end();

	/* a file with no image header is a plain list of commands */
	ut_assertok(run_command("source " VFS_PATH, 0));
	ut_assert_nextline("## Executing script from '" VFS_PATH "'");
	ut_assert_nextline(SCRIPT_LINE);
	ut_assert_console_end();

	/* a path which is not there */
	ut_asserteq(1, run_command("source /no-such-script", 0));
	ut_assert_nextline("## Executing script from '/no-such-script'");
	ut_assert_nextline("## Cannot find script '/no-such-script'");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_source_vfs, UTF_CONSOLE | UTF_DM | UTF_SCAN_FDT);
