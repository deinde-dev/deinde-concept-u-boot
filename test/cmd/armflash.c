// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the afs command
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <command.h>
#include <console.h>
#include <env.h>
#include <flash.h>
#include <malloc.h>
#include <mapmem.h>
#include <linux/string.h>
#include <test/cmd.h>
#include <test/ut.h>

/* name the image carries in the 32-byte field at the end of its sector */
#define IMG_NAME	"sandbox-image"

/* size of the image payload, which sits at the start of the sector */
#define PAYLOAD_SIZE	0x20

/* byte the payload is filled with */
#define PAYLOAD_FILL	0x5a

/* address the image asks to be loaded at when the command is given none */
#define LOAD_ADDR	0x1000000

/*
 * Layout of the footer this test writes, as offsets back from the end of the
 * sector. The image info is 0x100 bytes before the name field, which is the
 * distance recorded at FOOT_INFO_BACK
 */
#define FOOT_SIZE	0x130
#define FOOT_NAME	0x30
#define FOOT_INFO_BACK	0x10
#define FOOT_VERSION	0x0c
#define FOOT_MAGIC2	0x08
#define FOOT_MAGIC1	0x04

/* the two words which make up the string "HSLFTOOF" at the very end */
#define AFS_MAGIC2	0x464c5348
#define AFS_MAGIC1	0x464f4f54

/* version the footer announces */
#define AFS_VERSION	2

/* distance from the name field back to the image info */
#define INFO_BACK	0x100

/* fields of the image info, as offsets from its start */
#define INFO_ENTRY	0x08
#define INFO_ATTRS	0x0c
#define INFO_REGIONS	0x10
#define INFO_LOAD_ADDR	0x14
#define INFO_SIZE	0x18
#define INFO_OFFSET	0x1c
#define INFO_BLOCK_START 0x54
#define INFO_BLOCK_END	0x58
#define INFO_CHECKSUM	0x8c

/* the command checksums 0x88 bytes from eight bytes into the image info */
#define SUM_START	0x08
#define SUM_SIZE	0x88

/* attribute value which marks the image as an ARM executable */
#define ATTR_EXECUTABLE	0x01

/**
 * afs_sum() - Add up words the way the command's checksum does
 *
 * The algorithm carries the overflow into the next word, so that the whole
 * footer sums to all ones when the stored checksum is right
 *
 * @words: Words to add up
 * @count: Number of words
 * Return: running sum
 */
static u32 afs_sum(const u32 *words, int count)
{
	u32 sum = 0;
	int i;

	for (i = 0; i < count; i++) {
		if (words[i] > ~sum)
			sum++;
		sum += words[i];
	}

	return sum;
}

/**
 * write_image() - Put an AFS image in the first sector of the flash
 *
 * This writes the payload at the start of the sector and the footer at its
 * end, as the command expects to find them. The sector is erased first, so
 * that the test can be run more than once in one session.
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int write_image(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	u32 *foot, *payload;
	ulong secend;

	ut_asserteq(FLASH_MAN_CFI, info->flash_id);
	ut_assert(info->sector_count > 1);
	secend = info->start[1];

	ut_assertok(run_command("erase 1:0", 0));

	payload = malloc(PAYLOAD_SIZE);
	foot = calloc(1, FOOT_SIZE);
	ut_assertnonnull(payload);
	ut_assertnonnull(foot);
	memset(payload, PAYLOAD_FILL, PAYLOAD_SIZE);

	/* the image info, which the footer points back to */
	foot[INFO_ENTRY / 4] = LOAD_ADDR;
	foot[INFO_ATTRS / 4] = ATTR_EXECUTABLE;
	foot[INFO_REGIONS / 4] = 1;
	foot[INFO_LOAD_ADDR / 4] = LOAD_ADDR;
	foot[INFO_SIZE / 4] = PAYLOAD_SIZE;
	foot[INFO_OFFSET / 4] = 0;
	foot[INFO_BLOCK_START / 4] = 0;
	foot[INFO_BLOCK_END / 4] = 0;

	/* the stored checksum takes the sum of the rest up to all ones */
	foot[INFO_CHECKSUM / 4] = ~afs_sum(foot + SUM_START / 4,
					   SUM_SIZE / 4 - 1);

	strcpy((char *)foot + INFO_BACK, IMG_NAME);
	foot[(FOOT_SIZE - FOOT_INFO_BACK) / 4] = INFO_BACK;
	foot[(FOOT_SIZE - FOOT_VERSION) / 4] = AFS_VERSION;
	foot[(FOOT_SIZE - FOOT_MAGIC2) / 4] = AFS_MAGIC2;
	foot[(FOOT_SIZE - FOOT_MAGIC1) / 4] = AFS_MAGIC1;

	ut_assertok(write_buff(info, (uchar *)payload, info->start[0],
			       PAYLOAD_SIZE));
	ut_assertok(write_buff(info, (uchar *)foot, secend - FOOT_SIZE,
			       FOOT_SIZE));

	free(foot);
	free(payload);

	/* the erase and the write both report their progress */
	console_record_reset();

	return 0;
}

/**
 * check_listing() - Check what the command says about the image
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_listing(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];

	ut_assert_nextline("Image: \"%s\" (v%d):", IMG_NAME, AFS_VERSION);
	ut_assert_nextline("    Entry point: 0x%08X", LOAD_ADDR);
	ut_assert_nextline("    Attributes: 0x%08X: ARM executable",
			   ATTR_EXECUTABLE);
	ut_assert_nextline("    Flash mem start: 0x%08lX", info->start[0]);
	ut_assert_nextline("    Flash mem end: 0x%08lX", info->start[0]);
	ut_assert_nextline("    region 0");
	ut_assert_nextline("        load address: %08X", LOAD_ADDR);
	ut_assert_nextline("        size: %08X", PAYLOAD_SIZE);
	ut_assert_nextline("        offset: %08X", 0);

	return 0;
}

/**
 * check_usage() - Check the usage message the command shows for a bad call
 *
 * The long help ends with a newline of its own, so the message finishes with
 * a blank line
 *
 * @uts: Test state
 * Return: 0 if OK, 1 on failure
 */
static int check_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("afs - show AFS partitions");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("afs no arguments");
	ut_assert_skip_to_line("    - load an image to the location specified");
	ut_assert_nextline_empty();
	ut_assert_console_end();

	return 0;
}

/* Test that the command finds and describes an image in the flash */
static int cmd_test_afs_base(struct unit_test_state *uts)
{
	ut_assertok(write_image(uts));

	ut_assertok(run_command("afs", 0));
	ut_assertok(check_listing(uts));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_afs_base, UTF_CONSOLE);

/* Test the exists sub-command, with a name which is there and one which is not */
static int cmd_test_afs_exists(struct unit_test_state *uts)
{
	ut_assertok(write_image(uts));

	ut_assertok(run_command("afs exists " IMG_NAME, 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("afs exists no-such-image", 0));
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_afs_exists, UTF_CONSOLE);

/* Test loading an image, both to its own address and to a given one */
static int cmd_test_afs_load(struct unit_test_state *uts)
{
	flash_info_t *info = &flash_info[0];
	char *filesize;
	void *buf, *ptr;
	ulong addr;

	ut_assertok(write_image(uts));

	filesize = strdup(env_get("filesize") ?: "");
	ut_assertnonnull(filesize);

	/* with no address the image goes where its header asks */
	ut_assertok(run_command("afs load " IMG_NAME, 0));
	ut_assert_nextline("loaded region 0 from %08lX to %08lX, %08X bytes",
			   info->start[0], (ulong)LOAD_ADDR, PAYLOAD_SIZE);
	ut_assert_console_end();
	ut_asserteq(PAYLOAD_SIZE, env_get_hex("filesize", 0));

	ptr = map_sysmem(LOAD_ADDR, PAYLOAD_SIZE);
	ut_assertf(!memchr_inv(ptr, PAYLOAD_FILL, PAYLOAD_SIZE),
		   "payload not loaded at its own address");
	unmap_sysmem(ptr);

	/* an address on the command line overrides the header's */
	buf = malloc(PAYLOAD_SIZE);
	ut_assertnonnull(buf);
	memset(buf, 0, PAYLOAD_SIZE);
	addr = map_to_sysmem(buf);

	ut_assertok(run_commandf("afs load " IMG_NAME " %lx", addr));
	ut_assert_nextline("loaded region 0 from %08lX to %08lX, %08X bytes",
			   info->start[0], addr, PAYLOAD_SIZE);
	ut_assert_console_end();
	ut_assertf(!memchr_inv(buf, PAYLOAD_FILL, PAYLOAD_SIZE),
		   "payload not loaded at the given address");

	free(buf);
	ut_assertok(env_set("filesize", *filesize ? filesize : NULL));
	free(filesize);

	return 0;
}
CMD_TEST(cmd_test_afs_load, UTF_CONSOLE);

/* Test the error paths: an unknown image and a malformed command */
static int cmd_test_afs_err(struct unit_test_state *uts)
{
	ut_assertok(write_image(uts));

	ut_asserteq(1, run_command("afs load no-such-image", 0));
	ut_assert_nextline("image \"no-such-image\" not found in flash");
	ut_assert_console_end();

	/* the command takes only its two sub-commands */
	ut_asserteq(1, run_command("afs bogus name", 0));
	ut_assertok(check_usage(uts));

	/* exists wants a name of its own */
	ut_asserteq(1, run_command("afs exists", 0));
	ut_assertok(check_usage(uts));

	/* and load takes at most an address after the name */
	ut_asserteq(1, run_command("afs load " IMG_NAME " 0 extra", 0));
	ut_assertok(check_usage(uts));

	return 0;
}
CMD_TEST(cmd_test_afs_err, UTF_CONSOLE);
