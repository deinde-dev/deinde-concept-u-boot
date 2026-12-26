// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the imls command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <flash.h>
#include <image.h>
#include <malloc.h>
#include <mapmem.h>
#include <u-boot/crc.h>
#include <linux/libfdt.h>
#include <linux/string.h>
#include <test/cmd.h>
#include <test/ut.h>

/* payload of the legacy image, chosen so the size is printed as 64 Bytes */
#define IMLS_DATA_LEN	0x40

/* space the FIT is built in, which must be a multiple of four for cp.l */
#define IMLS_FIT_SIZE	0x400

/* geometry of nand0, the smallest of the emulated sandbox chips */
#define IMLS_NAND_ERASE	0x2000
#define IMLS_NAND_PAGE	0x200

/* values recorded in the headers, so that the test can check what is printed */
#define IMLS_LOAD	0x12345678
#define IMLS_ENTRY	0x1234567c
#define IMLS_NAME	"imls test image"
#define IMLS_FIT_DESC	"imls test FIT"
#define IMLS_IMAGE_DESC	"imls test kernel"

/**
 * make_image() - Build a legacy image in memory
 *
 * The payload is a byte ramp, so that a change to any of it alters the CRC.
 *
 * @buf: Buffer to build the image in, at least sizeof(*hdr) + IMLS_DATA_LEN
 * @dcrc: true to record the correct data CRC, false to record a wrong one
 */
static void make_image(void *buf, bool dcrc)
{
	struct legacy_img_hdr *hdr = buf;
	u8 *data;
	int i;

	memset(hdr, '\0', sizeof(*hdr));
	data = (u8 *)(hdr + 1);
	for (i = 0; i < IMLS_DATA_LEN; i++)
		data[i] = i;

	image_set_magic(hdr, IH_MAGIC);
	image_set_time(hdr, 0);
	image_set_size(hdr, IMLS_DATA_LEN);
	image_set_load(hdr, IMLS_LOAD);
	image_set_ep(hdr, IMLS_ENTRY);
	image_set_dcrc(hdr, crc32(0, data, IMLS_DATA_LEN) + (dcrc ? 0 : 1));
	image_set_os(hdr, IH_OS_LINUX);
	image_set_arch(hdr, IH_ARCH_SANDBOX);
	image_set_type(hdr, IH_TYPE_KERNEL);
	image_set_comp(hdr, IH_COMP_NONE);
	image_set_name(hdr, IMLS_NAME);

	/* the header CRC covers the header with its own CRC field left zero */
	image_set_hcrc(hdr, crc32(0, (u8 *)hdr, sizeof(*hdr)));
}

/**
 * prog_image() - Program a legacy image into one sector of the flash
 *
 * The image is built in ordinary memory and copied into the flash with the cp
 * command, so that the device sees the same writes a real one would.
 *
 * @uts: Test state
 * @sect: Sector of the first bank to program
 * @dcrc: true to record the correct data CRC, false to record a wrong one
 * Return: 0 if OK, 1 on failure
 */
static int prog_image(struct unit_test_state *uts, int sect, bool dcrc)
{
	uint len = sizeof(struct legacy_img_hdr) + IMLS_DATA_LEN;
	flash_info_t *info = &flash_info[0];
	void *buf;
	ulong src;

	buf = malloc(len);
	ut_assertnonnull(buf);
	make_image(buf, dcrc);
	src = map_to_sysmem(buf);

	ut_assertok(run_commandf("cp.b %lx %lx %x", src, info->start[sect],
				 len));
	ut_assert_nextline("Copy to Flash... done");
	free(buf);
	console_record_reset();

	return 0;
}

/**
 * make_fit() - Build a FIT in memory
 *
 * The FIT holds a single kernel image with a payload of IMLS_DATA_LEN bytes.
 * It is built with libfdt, so that the test needs no image file and no mkimage.
 *
 * @uts: Test state
 * @fit: Buffer to build the FIT in, of IMLS_FIT_SIZE bytes
 * Return: 0 if OK, 1 on failure
 */
static int make_fit(struct unit_test_state *uts, void *fit)
{
	u8 data[IMLS_DATA_LEN];
	int images, node;
	int i;

	for (i = 0; i < IMLS_DATA_LEN; i++)
		data[i] = i;

	memset(fit, '\0', IMLS_FIT_SIZE);
	ut_assertok(fdt_create_empty_tree(fit, IMLS_FIT_SIZE));
	ut_assertok(fdt_setprop_string(fit, 0, FIT_DESC_PROP, IMLS_FIT_DESC));
	ut_assertok(fdt_setprop_u32(fit, 0, FIT_TIMESTAMP_PROP, 0));

	images = fdt_add_subnode(fit, 0, "images");
	ut_assert(images > 0);

	node = fdt_add_subnode(fit, images, "kernel");
	ut_assert(node > 0);
	ut_assertok(fdt_setprop_string(fit, node, FIT_DESC_PROP,
				       IMLS_IMAGE_DESC));
	ut_assertok(fdt_setprop(fit, node, FIT_DATA_PROP, data, IMLS_DATA_LEN));
	ut_assertok(fdt_setprop_string(fit, node, FIT_TYPE_PROP, "kernel"));
	ut_assertok(fdt_setprop_string(fit, node, FIT_ARCH_PROP, "sandbox"));
	ut_assertok(fdt_setprop_string(fit, node, FIT_OS_PROP, "linux"));
	ut_assertok(fdt_setprop_string(fit, node, FIT_COMP_PROP, "none"));
	ut_assertok(fdt_setprop_u32(fit, node, FIT_LOAD_PROP, IMLS_LOAD));
	ut_assertok(fdt_setprop_u32(fit, node, FIT_ENTRY_PROP, IMLS_ENTRY));

	return 0;
}

/**
 * check_contents() - Check the header fields printed for the legacy image
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_contents(struct unit_test_state *uts)
{
	ut_assert_nextline("   Image Name:   " IMLS_NAME);
	if (IMAGE_ENABLE_TIMESTAMP)
		ut_assert_nextline("   Created:      1970-01-01   0:00:00 UTC");
	ut_assert_nextline(
		"   Image Type:   Sandbox Linux Kernel Image (uncompressed)");
	ut_assert_nextline("   Data Size:    64 Bytes = 64 Bytes");
	ut_assert_nextline("   Load Address: %08x", IMLS_LOAD);
	ut_assert_nextline("   Entry Point:  %08x", IMLS_ENTRY);

	return 0;
}

/**
 * imls_reset() - Put the emulated bank back the way it starts out
 *
 * Every test shares the one device, so each must leave it fully erased.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int imls_reset(struct unit_test_state *uts)
{
	ut_assertok(run_command("erase all", 0));
	console_record_reset();

	return 0;
}

/**
 * check_nand_start() - Account for the line which starts the NAND search
 *
 * The NAND half of the command prints a blank line before whatever it finds,
 * separating it from the NOR listing, so with CONFIG_CMD_IMLS_NAND on there
 * is one more line to read.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_nand_start(struct unit_test_state *uts)
{
	if (IS_ENABLED(CONFIG_CMD_IMLS_NAND))
		ut_assert_nextline_empty();

	return 0;
}

/**
 * nand_testable() - Check whether the NAND search can be exercised
 *
 * The chip the tests write to is the sandbox emulator, and the image is put
 * there with the nand command, so both are needed as well as the search
 * itself.
 *
 * Return: true if the NAND tests can run, false to skip them
 */
static bool nand_testable(void)
{
	return IS_ENABLED(CONFIG_CMD_IMLS_NAND) &&
		IS_ENABLED(CONFIG_NAND_SANDBOX) && IS_ENABLED(CONFIG_CMD_NAND);
}

/**
 * nand_reset() - Make nand0 current and erase the block the tests use
 *
 * The current device is a global which the other nand tests move about, and
 * the chip holds whatever was last written to it, so put both back to a known
 * state at the start of each test and again at the end.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int nand_reset(struct unit_test_state *uts)
{
	ut_assertok(run_command("nand device 0", 0));
	ut_assertok(run_commandf("nand erase 0 %x", IMLS_NAND_ERASE));
	console_record_reset();

	return 0;
}

/**
 * prog_nand_image() - Program a legacy image into the first block of nand0
 *
 * The image is built in ordinary memory and written with the nand command, so
 * that the chip sees the same writes a real one would. A whole page is
 * written, since that is the smallest unit the chip takes.
 *
 * @uts: Test state
 * @dcrc: true to record the correct data CRC, false to record a wrong one
 * Return: 0 if OK, 1 on failure
 */
static int prog_nand_image(struct unit_test_state *uts, bool dcrc)
{
	void *buf;
	ulong src;

	buf = malloc(IMLS_NAND_PAGE);
	ut_assertnonnull(buf);
	memset(buf, 0xff, IMLS_NAND_PAGE);
	make_image(buf, dcrc);
	src = map_to_sysmem(buf);

	ut_assertok(run_commandf("nand write %lx 0 %x", src, IMLS_NAND_PAGE));
	ut_assert_nextline_empty();
	ut_assert_nextline("NAND write: device 0 offset 0x0, size 0x%x",
			   IMLS_NAND_PAGE);
	ut_assert_nextline(" %d bytes written: OK", IMLS_NAND_PAGE);
	ut_assert_console_end();
	free(buf);

	return 0;
}

/* Test that an erased bank holds nothing the command reports */
static int cmd_test_imls_base(struct unit_test_state *uts)
{
	ut_assertok(imls_reset(uts));

	ut_assertok(run_command("imls", 0));
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_imls_base, UTF_CONSOLE);

/* Test that a legacy image in the flash is listed with its contents */
static int cmd_test_imls_legacy(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(prog_image(uts, 0, true));

	ut_assertok(run_command("imls", 0));
	ut_assert_nextline("Legacy Image at %08lX:", info->start[0]);
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... OK");
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	ut_assertok(imls_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_legacy, UTF_CONSOLE);

/* Test that the command reports an image whose payload is damaged */
static int cmd_test_imls_dcrc(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(prog_image(uts, 0, false));

	/* the header is sound, so the image is listed and then rejected */
	ut_assertok(run_command("imls", 0));
	ut_assert_nextline("Legacy Image at %08lX:", info->start[0]);
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... Bad Data CRC");
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	ut_assertok(imls_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_dcrc, UTF_CONSOLE);

/* Test that an image with a damaged header is passed over in silence */
static int cmd_test_imls_hcrc(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	struct legacy_img_hdr *hdr;

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(prog_image(uts, 0, true));

	/*
	 * Clear a bit of the name, which a NOR device allows, leaving the
	 * magic number in place and the header CRC wrong
	 */
	hdr = map_sysmem(info->start[0], sizeof(*hdr));
	hdr->ih_name[0] &= ~1;
	unmap_sysmem(hdr);

	ut_assertok(run_command("imls", 0));
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	ut_assertok(imls_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_hcrc, UTF_CONSOLE);

/* Test that every sector of the bank is searched, in address order */
static int cmd_test_imls_sectors(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];

	if (!IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(prog_image(uts, 2, true));
	ut_assertok(prog_image(uts, 1, true));

	ut_assertok(run_command("imls", 0));
	ut_assert_nextline("Legacy Image at %08lX:", info->start[1]);
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... OK");
	ut_assert_nextline("Legacy Image at %08lX:", info->start[2]);
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... OK");
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	ut_assertok(imls_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_sectors, UTF_CONSOLE);

/* Test that a FIT in the flash is listed as well */
static int cmd_test_imls_fit(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	void *buf;
	ulong src;

	if (!IS_ENABLED(CONFIG_FIT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));

	buf = malloc(IMLS_FIT_SIZE);
	ut_assertnonnull(buf);
	ut_assertok(make_fit(uts, buf));
	src = map_to_sysmem(buf);
	ut_assertok(run_commandf("cp.b %lx %lx %x", src, info->start[0],
				 IMLS_FIT_SIZE));
	ut_assert_nextline("Copy to Flash... done");
	free(buf);
	console_record_reset();

	ut_assertok(run_command("imls", 0));
	ut_assert_nextline("FIT Image at %08lX:", info->start[0]);
	ut_assert_nextline("   FIT description: " IMLS_FIT_DESC);
	ut_assert_nextline("   Created:         1970-01-01   0:00:00 UTC");
	ut_assert_nextline("    Image 0 (kernel)");
	ut_assert_nextline("     Description:   " IMLS_IMAGE_DESC);
	ut_assert_nextline("     Created:       1970-01-01   0:00:00 UTC");
	ut_assert_nextline("     Type:          Kernel Image");
	ut_assert_nextline("     Compression:   uncompressed");

	/* the offset of the data depends on how libfdt lays out the tree */
	ut_assert_nextlinen("     Data Start:    0x");
	ut_assert_nextline("     Data Size:     64 Bytes = 64 Bytes");
	ut_assert_nextline("     Architecture:  Sandbox");
	ut_assert_nextline("     OS:            Linux");
	ut_assert_nextline("     Load Address:  0x%08x", IMLS_LOAD);
	ut_assert_nextline("     Entry Point:   0x%08x", IMLS_ENTRY);
	ut_assertok(check_nand_start(uts));
	ut_assert_console_end();

	ut_assertok(imls_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_fit, UTF_CONSOLE);

/* Test that a legacy image in NAND flash is listed with its contents */
static int cmd_test_imls_nand(struct unit_test_state *uts)
{
	if (!nand_testable() || !IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(nand_reset(uts));
	ut_assertok(prog_nand_image(uts, true));

	/* the NOR bank is erased, so the blank line comes first */
	ut_assertok(run_command("imls", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Legacy Image at NAND device 0 offset 00000000:");
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... OK");
	ut_assert_console_end();

	ut_assertok(nand_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_nand, UTF_CONSOLE);

/* Test that a NAND image whose payload is damaged is reported as such */
static int cmd_test_imls_nand_dcrc(struct unit_test_state *uts)
{
	if (!nand_testable() || !IS_ENABLED(CONFIG_LEGACY_IMAGE_FORMAT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(nand_reset(uts));
	ut_assertok(prog_nand_image(uts, false));

	ut_assertok(run_command("imls", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("Legacy Image at NAND device 0 offset 00000000:");
	ut_assertok(check_contents(uts));
	ut_assert_nextline("   Verifying Checksum ... Bad Data CRC");
	ut_assert_console_end();

	ut_assertok(nand_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_nand_dcrc, UTF_CONSOLE);

/* Test that a FIT in NAND flash is listed as well */
static int cmd_test_imls_nand_fit(struct unit_test_state *uts)
{
	void *buf;
	ulong src;

	if (!nand_testable() || !IS_ENABLED(CONFIG_FIT))
		return -EAGAIN;

	ut_assertok(imls_reset(uts));
	ut_assertok(nand_reset(uts));

	buf = malloc(IMLS_FIT_SIZE);
	ut_assertnonnull(buf);
	ut_assertok(make_fit(uts, buf));
	src = map_to_sysmem(buf);
	ut_assertok(run_commandf("nand write %lx 0 %x", src, IMLS_FIT_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("NAND write: device 0 offset 0x0, size 0x%x",
			   IMLS_FIT_SIZE);
	ut_assert_nextline(" %d bytes written: OK", IMLS_FIT_SIZE);
	ut_assert_console_end();
	free(buf);

	ut_assertok(run_command("imls", 0));
	ut_assert_nextline_empty();
	ut_assert_nextline("FIT Image at NAND device 0 offset 00000000:");
	ut_assert_nextline("   FIT description: " IMLS_FIT_DESC);
	ut_assert_nextline("   Created:         1970-01-01   0:00:00 UTC");
	ut_assert_nextline("    Image 0 (kernel)");
	ut_assert_nextline("     Description:   " IMLS_IMAGE_DESC);
	ut_assert_nextline("     Created:       1970-01-01   0:00:00 UTC");
	ut_assert_nextline("     Type:          Kernel Image");
	ut_assert_nextline("     Compression:   uncompressed");

	/* the offset of the data depends on how libfdt lays out the tree */
	ut_assert_nextlinen("     Data Start:    0x");
	ut_assert_nextline("     Data Size:     64 Bytes = 64 Bytes");
	ut_assert_nextline("     Architecture:  Sandbox");
	ut_assert_nextline("     OS:            Linux");
	ut_assert_nextline("     Load Address:  0x%08x", IMLS_LOAD);
	ut_assert_nextline("     Entry Point:   0x%08x", IMLS_ENTRY);
	ut_assert_console_end();

	ut_assertok(nand_reset(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_nand_fit, UTF_CONSOLE);

/**
 * check_usage() - Check the usage message which the command shows
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("imls - list all images found in flash");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("imls ");
		ut_assert_nextline(
			"    - Prints information about all images found at sector/block");
		ut_assert_nextline("      boundaries in nor/nand flash.");
	}
	ut_assert_console_end();

	return 0;
}

/* Test that the command takes neither an argument nor an option */
static int cmd_test_imls_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("imls extra", 0));
	ut_assertok(check_usage(uts));

	ut_asserteq(1, run_command("imls -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_imls_usage, UTF_CONSOLE);
