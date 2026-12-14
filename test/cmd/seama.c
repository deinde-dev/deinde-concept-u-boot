// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the seama command
 *
 * Copyright (C) 2021 Linus Walleij <linus.walleij@linaro.org>
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <env.h>
#include <malloc.h>
#include <mapmem.h>
#include <asm/unaligned.h>
#include <test/cmd.h>
#include <test/ut.h>

/* Geometry of nand0, the chip the command always reads from */
#define NAND0_ERASE	0x2000
#define NAND0_PAGE	0x200

/* Header layout, as described in cmd/seama.c */
#define SEAMA_MAGIC		0x5ea3a417
#define SEAMA_HDR_NO_META_SZ	28

/* Metadata and payload of the image the tests build */
#define SM_META		"seama image"
#define SM_META_LEN	(sizeof(SM_META) - 1)
#define SM_DATA_LEN	0x40

/* Digest recorded in the header, so that the test can check what is printed */
#define SM_MD5		"000102030405060708090a0b0c0d0e0f"

/**
 * make_image() - Build a page holding a SEAMA image
 *
 * Every field of the header is big endian, which is the format the command
 * expects. The payload is a byte ramp, so that the byte-swapping the command
 * does shows up in the result.
 *
 * @magic: Magic number to record, so that a test can make the image invalid
 * Return: pointer to the page, or NULL if out of memory
 */
static void *make_image(u32 magic)
{
	u8 *hdr, *data;
	int i;

	hdr = malloc(NAND0_PAGE);
	if (!hdr)
		return NULL;
	memset(hdr, '\0', NAND0_PAGE);

	put_unaligned_be32(magic, hdr);

	/* the reserved half of this word stays zero */
	put_unaligned_be32(SM_META_LEN, hdr + 4);
	put_unaligned_be32(SM_DATA_LEN, hdr + 8);
	for (i = 0; i < 16; i++)
		hdr[12 + i] = i;
	memcpy(hdr + SEAMA_HDR_NO_META_SZ, SM_META, SM_META_LEN);

	data = hdr + SEAMA_HDR_NO_META_SZ + SM_META_LEN;
	for (i = 0; i < SM_DATA_LEN; i++)
		data[i] = i;

	return hdr;
}

/**
 * setup_test() - Make the chip current, an image and a buffer to load it into
 *
 * The first block is erased, so that the chip holds nothing which looks like
 * an image until a test writes one. Another test may have left a different
 * chip current, and 'nand erase' uses that one, so set it here as well.
 *
 * @uts: Test state
 * @imgp: Returns a page holding the image, to be freed by the caller
 * @loadp: Returns the buffer to load into, to be freed by the caller
 * @addrp: Returns the address of that buffer, as the command takes it
 * Return: 0 if OK, other value on error
 */
static int setup_test(struct unit_test_state *uts, void **imgp, void **loadp,
		      ulong *addrp)
{
	void *img, *load;

	ut_assertok(run_command("nand device 0", 0));

	img = make_image(SEAMA_MAGIC);
	ut_assertnonnull(img);
	load = malloc(NAND0_PAGE);
	ut_assertnonnull(load);
	memset(load, '\0', NAND0_PAGE);

	ut_assertok(run_commandf("nand erase 0 %x", NAND0_ERASE));
	console_record_reset();

	*imgp = img;
	*loadp = load;
	*addrp = map_to_sysmem(load);

	return 0;
}

/**
 * write_image() - Write an image to the first block of nand0
 *
 * @uts: Test state
 * @img: Page holding the image
 * Return: 0 if OK, other value on error
 */
static int write_image(struct unit_test_state *uts, void *img)
{
	ut_assertok(run_commandf("nand write %lx 0 %x",
				 (ulong)map_to_sysmem(img), NAND0_PAGE));
	console_record_reset();

	return 0;
}

/**
 * check_load() - Check the report of a successful load
 *
 * @uts: Test state
 * @addr: Address the image is loaded to
 * @index: Image index the command is given
 * Return: 0 if OK, other value on error
 */
static int check_load(struct unit_test_state *uts, ulong addr, uint index)
{
	ulong data = addr + SEAMA_HDR_NO_META_SZ + SM_META_LEN;

	ut_assert_nextline("Loading SEAMA image %u from nand0", index);
	ut_assert_nextline("SEMA IMAGE:");
	ut_assert_nextline("  metadata size %d", (int)SM_META_LEN);
	ut_assert_nextline("  image size %d", SM_DATA_LEN);
	ut_assert_nextline("  checksum " SM_MD5);
	ut_assert_nextline("Decoding SEAMA image 0x%08lx..0x%08lx to 0x%08lx",
			   data, data + SM_DATA_LEN, addr);
	ut_assert_console_end();

	return 0;
}

/**
 * check_data() - Check that the payload arrives byte-swapped
 *
 * The command moves the payload to the start of the buffer, swapping each
 * 32-bit word as it goes, so the words in memory hold the big-endian values
 * from the image.
 *
 * @uts: Test state
 * @img: Page holding the image
 * @load: Buffer the image is loaded into
 * Return: 0 if OK, other value on error
 */
static int check_data(struct unit_test_state *uts, void *img, void *load)
{
	const u8 *src = (u8 *)img + SEAMA_HDR_NO_META_SZ + SM_META_LEN;
	const u32 *dst = load;
	int i;

	for (i = 0; i < SM_DATA_LEN; i += sizeof(u32))
		ut_asserteq(get_unaligned_be32(src + i), dst[i / sizeof(u32)]);

	return 0;
}

/**
 * check_usage() - Check the usage message
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("seama - Load the SEAMA image and sets envs");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("seama <addr> [imageindex]");
	ut_assert_console_end();

	return 0;
}

/* Test loading an image with the index left out */
static int cmd_test_seama_base(struct unit_test_state *uts)
{
	void *img, *load;
	char *old;
	ulong addr;

	if (!IS_ENABLED(CONFIG_NAND_SANDBOX))
		return -EAGAIN;

	old = strdup(env_get("seama_image_size") ?: "");
	ut_assertnonnull(old);
	ut_assertok(setup_test(uts, &img, &load, &addr));
	ut_assertok(write_image(uts, img));

	ut_assertok(run_commandf("seama %lx", addr));
	ut_assertok(check_load(uts, addr, 0));
	ut_assertok(check_data(uts, img, load));

	/* the size of the payload alone is recorded, not that of the image */
	ut_asserteq(SM_DATA_LEN, env_get_hex("seama_image_size", 0));
	ut_assertok(env_set("seama_image_size", *old ? old : NULL));
	free(old);

	free(load);
	free(img);

	return 0;
}
CMD_TEST(cmd_test_seama_base, UTF_CONSOLE);

/* Test loading an image with the index given */
static int cmd_test_seama_index(struct unit_test_state *uts)
{
	void *img, *load;
	char *old;
	ulong addr;

	if (!IS_ENABLED(CONFIG_NAND_SANDBOX))
		return -EAGAIN;

	old = strdup(env_get("seama_image_size") ?: "");
	ut_assertnonnull(old);
	ut_assertok(setup_test(uts, &img, &load, &addr));
	ut_assertok(write_image(uts, img));

	ut_assertok(run_commandf("seama %lx 0", addr));
	ut_assertok(check_load(uts, addr, 0));
	ut_assertok(check_data(uts, img, load));

	ut_assertok(env_set("seama_image_size", *old ? old : NULL));
	free(old);

	free(load);
	free(img);

	return 0;
}
CMD_TEST(cmd_test_seama_index, UTF_CONSOLE);

/* Test that an erased chip holds no image the command will accept */
static int cmd_test_seama_magic(struct unit_test_state *uts)
{
	void *img, *load;
	ulong addr;

	if (!IS_ENABLED(CONFIG_NAND_SANDBOX))
		return -EAGAIN;

	ut_assertok(setup_test(uts, &img, &load, &addr));

	ut_asserteq(1, run_commandf("seama %lx", addr));
	ut_assert_nextline("Loading SEAMA image 0 from nand0");
	ut_assert_nextline("Invalid SEAMA image magic: 0xffffffff");
	ut_assert_console_end();

	free(load);
	free(img);

	return 0;
}
CMD_TEST(cmd_test_seama_magic, UTF_CONSOLE);

/* Test that the command needs a load address */
static int cmd_test_seama_usage(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("seama", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_seama_usage, UTF_CONSOLE);

/* Test that an option is refused, since the command has none */
static int cmd_test_seama_opt(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("seama -x", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_seama_opt, UTF_CONSOLE);

/* Test that a fourth argument is refused */
static int cmd_test_seama_extra(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("seama 1000 0 0", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_seama_extra, UTF_CONSOLE);

/* Test that a load address of zero is refused */
static int cmd_test_seama_addr(struct unit_test_state *uts)
{
	ut_asserteq(1, run_command("seama 0", 0));
	ut_assert_nextline("Invalid load address");
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_seama_addr, UTF_CONSOLE);
