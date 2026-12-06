// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the spl command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <bootm.h>
#include <env.h>
#include <image.h>
#include <lmb.h>
#include <malloc.h>
#include <mapmem.h>
#include <asm/global_data.h>
#include <linux/libfdt.h>
#include <u-boot/crc.h>
#include <test/cmd.h>
#include <test/ut.h>

DECLARE_GLOBAL_DATA_PTR;

/* where the kernel is loaded and entered, as recorded in the image header */
#define KERN_LOAD	0x1000000
#define KERN_ENTRY	(KERN_LOAD + 4)

/* size of the kernel in the image, a multiple of four */
#define KERN_LEN	0x40

/* size of the devicetree handed to the command */
#define FDT_LEN		0x400

/* name recorded in the image header */
#define IMAGE_NAME	"spl test"

/* lines of the usage message which are too long to write inline */
#define USAGE_KERNEL \
	"\t\t\tkernel is loaded as part of the boot process, " \
	"but it is not started."
#define USAGE_INITRD \
	"\t\t\tcan be set to \"-\" if fdt_addr without initrd_addr is used."

/**
 * make_image() - Build a legacy kernel image for sandbox
 *
 * The image holds a pattern in place of a kernel, which is never entered: the
 * command stops short of booting.
 *
 * @uts: Test state
 * @addrp: Returns the address of the image
 * Return: 0 if OK, 1 on failure
 */
static int make_image(struct unit_test_state *uts, ulong *addrp)
{
	struct legacy_img_hdr *hdr;
	u8 kern[KERN_LEN];
	uint i;

	for (i = 0; i < KERN_LEN; i++)
		kern[i] = 0x10 + i;

	hdr = calloc(1, sizeof(*hdr) + KERN_LEN);
	ut_assertnonnull(hdr);
	memcpy(hdr + 1, kern, KERN_LEN);

	image_set_magic(hdr, IH_MAGIC);
	image_set_size(hdr, KERN_LEN);
	image_set_load(hdr, KERN_LOAD);
	image_set_ep(hdr, KERN_ENTRY);
	image_set_dcrc(hdr, crc32(0, kern, KERN_LEN));
	image_set_os(hdr, IH_OS_LINUX);
	image_set_arch(hdr, IH_ARCH_SANDBOX);
	image_set_type(hdr, IH_TYPE_KERNEL);
	image_set_comp(hdr, IH_COMP_NONE);
	image_set_name(hdr, IMAGE_NAME);

	/* the header CRC covers the header with its own CRC field left zero */
	image_set_hcrc(hdr, crc32(0, (u8 *)hdr, sizeof(*hdr)));

	*addrp = map_to_sysmem(hdr);

	return 0;
}

/**
 * make_fdt() - Build an empty devicetree for the command to export
 *
 * @uts: Test state
 * @addrp: Returns the address of the devicetree
 * Return: 0 if OK, 1 on failure
 */
static int make_fdt(struct unit_test_state *uts, ulong *addrp)
{
	void *fdt;

	fdt = calloc(1, FDT_LEN);
	ut_assertnonnull(fdt);
	ut_assertok(fdt_create_empty_tree(fdt, FDT_LEN));
	*addrp = map_to_sysmem(fdt);

	return 0;
}

/**
 * check_image() - Check the image information which bootm shows
 *
 * @uts: Test state
 * @addr: Address of the image
 * Return: 0 if OK, 1 on failure
 */
static int check_image(struct unit_test_state *uts, ulong addr)
{
	ut_assert_nextline("   Image Name:   %s", IMAGE_NAME);
	ut_assert_nextline("   Created:      1970-01-01   0:00:00 UTC");
	ut_assert_nextline(
		"   Image Type:   Sandbox Linux Kernel Image (uncompressed)");
	ut_assert_nextline("   Data Size:    %d Bytes = %d Bytes", KERN_LEN,
			   KERN_LEN);
	ut_assert_nextline("   Load Address: %08x", KERN_LOAD);
	ut_assert_nextline("   Entry Point:  %08x", KERN_ENTRY);
	ut_assert_nextline("   Verifying Checksum ... OK");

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
	ut_assert_nextline("spl - SPL configuration");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(
		"spl export fdt [kernel_addr] [initrd_addr] [fdt_addr]");
	ut_assert_nextline(
		"\tkernel_addr\taddress where a kernel image is stored.");
	ut_assert_nextline(USAGE_KERNEL);
	ut_assert_nextline("\tinitrd_addr\taddress of initial ramdisk");
	ut_assert_nextline(USAGE_INITRD);
	ut_assert_nextline("\tfdt_addr\tthe address of the device tree.");
	ut_assert_console_end();

	return 0;
}

/*
 * The tests which export a devicetree put the LMB state back, since the
 * command reserves memory for the relocated devicetree and the tests which
 * follow would otherwise see it. LMB tells the EFI subsystem about each
 * reservation as well, which lmb_restore() cannot undo, so those tests take
 * UTF_EFI and get an EFI memory map of their own.
 */

/* Test exporting a devicetree with the arguments a kernel is booted with */
static int cmd_test_spl_base(struct unit_test_state *uts)
{
	const void *blob;
	ulong kern, fdt, addr;
	struct lmb store;
	uint len;

	ut_assertok(make_image(uts, &kern));
	ut_assertok(make_fdt(uts, &fdt));
	ut_assertok(lmb_save(&store));

	ut_assertok(run_commandf("spl export fdt %lx - %lx", kern, fdt));

	ut_assert_nextline("## Booting kernel from Legacy Image at %08lx ...",
			   kern);
	ut_assertok(check_image(uts, kern));
	ut_assert_nextline("## Flattened Device Tree blob at %08lx", fdt);
	ut_assert_nextline("   Booting using the fdt blob at 0x%lx", fdt);
	ut_assert_nextline("Working FDT set to %lx", fdt);
	ut_assert_nextline("   Loading Kernel Image to %x", KERN_LOAD);

	/*
	 * the relocated devicetree is reported as a host pointer, which is not
	 * the address it has within U-Boot, so skip those lines
	 */
	ut_assert_skip_to_linen("   Loading Device Tree to ");
	ut_assert_skip_to_linen("Working FDT set to ");

	/* sandbox implements neither the cmdline nor the bd_t sub-command */
	ut_assert_nextline("subcommand failed (err=%d)", -ENOSYS);
	ut_assert_nextline("subcommand failed (err=%d)", -ENOSYS);

	ut_assert_skip_to_linen("Working FDT set to ");

	/* the address which the command reports is the one it sets */
	addr = env_get_hex("fdtargsaddr", 0);
	ut_assert(addr >= gd->ram_base);
	ut_assert(addr < gd->ram_base + gd->ram_size);
	ut_assert_nextline("Argument image is now in RAM: 0x%lx", addr);
	ut_assert_console_end();

	/* the exported devicetree is there, with the length the command gives */
	blob = map_sysmem(addr, 0);
	ut_assertok(fdt_check_header(blob));
	len = env_get_hex("fdtargslen", 0);
	ut_asserteq(fdt_totalsize(blob), len);

	/* the boot process adds a chosen node, which the empty tree has not */
	ut_assert(fdt_path_offset(blob, "/chosen") >= 0);

	unmap_sysmem(blob);
	lmb_restore(&store);
	ut_assertok(env_set("fdtargsaddr", NULL));
	ut_assertok(env_set("fdtargslen", NULL));

	return 0;
}
CMD_TEST(cmd_test_spl_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that the command reports an image with no devicetree */
static int cmd_test_spl_nofdt(struct unit_test_state *uts)
{
	struct lmb store;
	ulong kern;

	ut_assertok(make_image(uts, &kern));
	ut_assertok(lmb_save(&store));

	ut_asserteq(1, run_commandf("spl export fdt %lx", kern));

	ut_assert_nextline("## Booting kernel from Legacy Image at %08lx ...",
			   kern);
	ut_assertok(check_image(uts, kern));
	ut_assert_nextline("   Loading Kernel Image to %x", KERN_LOAD);
	ut_assert_nextline("subcommand failed (err=%d)", -ENOSYS);
	ut_assert_nextline("subcommand failed (err=%d)", -ENOSYS);
	ut_assert_nextline("No devicetree to export");
	ut_assert_console_end();

	lmb_restore(&store);

	return 0;
}
CMD_TEST(cmd_test_spl_nofdt, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that the command reports a failure of the bootm sub-commands */
static int cmd_test_spl_badimage(struct unit_test_state *uts)
{
	struct lmb store;
	ulong fdt;

	/* a devicetree is not an image which bootm can make sense of */
	ut_assertok(make_fdt(uts, &fdt));
	ut_assertok(lmb_save(&store));

	ut_asserteq(1, run_commandf("spl export fdt %lx - %lx", fdt, fdt));

	ut_assert_skip_to_line("ERROR prep subcommand failed!");
	ut_assert_console_end();

	lmb_restore(&store);

	return 0;
}
CMD_TEST(cmd_test_spl_badimage, UTF_CONSOLE | UTF_SCAN_FDT | UTF_EFI);

/* Test that the command shows its usage message */
static int cmd_test_spl_usage(struct unit_test_state *uts)
{
	/* a sub-command is required */
	ut_asserteq(1, run_command("spl", 0));
	ut_assertok(check_usage(uts));

	/* 'export' is the only sub-command */
	ut_asserteq(1, run_command("spl bad", 0));
	ut_assertok(check_usage(uts));

	/* 'export' needs a sub-command of its own */
	ut_asserteq(1, run_command("spl export", 0));
	ut_assertok(check_usage(uts));

	/* 'fdt' is the only thing which can be exported */
	ut_asserteq(1, run_command("spl export bad", 0));
	ut_assertok(check_usage(uts));

	/* the command takes no options */
	ut_asserteq(1, run_command("spl -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_spl_usage, UTF_CONSOLE);
