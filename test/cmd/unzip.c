// SPDX-License-Identifier: GPL-2.0-or-later
/*
 * Tests for zip/unzip/gzwrite commands
 *
 * Copyright 2026, Marek Vasut <marek.vasut+renesas@mailbox.org>
 */

#include <command.h>
#include <env.h>
#include <dm.h>
#include <dm/lists.h>
#include <dm/test.h>
#include <linux/sizes.h>
#include <mapmem.h>
#include <part.h>
#include <test/cmd.h>
#include <test/test.h>
#include <test/ut.h>
#include <u-boot/crc.h>

/*
 * MMC device used for the gzwrite tests. Most commands take the device number
 * in hex, while 'mmc dev' takes it in decimal, as it is shown
 */
#define GZ_MMC_DEV	19
#define GZ_MMC_STR	"13"

/* sys/random.h is not accessible */
extern ssize_t getrandom(void *buf, size_t size, unsigned int flags);

static const ssize_t sizes[] = { 32, SZ_1K, SZ_4K, SZ_1M, SZ_16M, SZ_1M - 1, SZ_1M + 1, 6758401 };

static int do_test_cmd_zip_unzip(struct unit_test_state *uts, ssize_t size,
				 const bool gzwrite)
{
	unsigned long loadaddr = env_get_ulong("loadaddr", 16, 0);
	unsigned long encaddr = loadaddr + size + 0x10000;
	unsigned long decaddr = encaddr + size + 0x10000;
	unsigned char *loadmap = map_sysmem(loadaddr, size);
	unsigned char *decmap = map_sysmem(decaddr, size);
	unsigned char *encmap = map_sysmem(encaddr, size);

	/*
	 * Prepare three buffers, $loadadd, $encaddr, $decaddr, and
	 * fill them all with random data. Add slight space between
	 * the compressed buffer 'encaddr' and uncompressed buffer
	 * 'decaddr', because the compressed data with gzip header
	 * might be longer than uncompressed source data 'loadaddr',
	 * and if the uncompressed data buffer 'decaddr' followed
	 * 'encaddr', the decompression could corrupt end of 'encaddr'
	 * buffer.
	 */

	ut_assert(getrandom(loadmap, size, 0) == size);
	ut_assert(getrandom(decmap, size, 0) == size);
	ut_assert(getrandom(encmap, size, 0) == size);

	/* Compress data in $loadaddr into $encaddr */
	ut_assertok(run_commandf("zip $loadaddr %zx %zx", size, encaddr));
	console_record_readline(uts->actual_str, sizeof(uts->actual_str));
	ut_assert(strstr(uts->actual_str, "Compressed size: "));

	if (gzwrite) {
		unsigned int sectsize = DIV_ROUND_UP(size, 512);
		u32 crc = crc32(0, loadmap, size);
		struct blk_desc *mmc_dev_desc;

		ut_assertok(run_commandf("gzwrite mmc " GZ_MMC_STR
					 " %zx $filesize", encaddr));
		ut_assert_skip_to_line("\t%zu bytes, crc 0x%08x", size, crc);

		ut_asserteq(GZ_MMC_DEV, blk_get_device_by_str("mmc", GZ_MMC_STR,
							      &mmc_dev_desc));
		ut_assertok(run_commandf("mmc dev %d", GZ_MMC_DEV));
		ut_assert_nextline("switch to partitions #0, OK");
		ut_assert_nextline("mmc19 is current device");

		ut_assertok(run_commandf("mmc read %zx 0 %x", decaddr, sectsize));
		ut_assert_nextline("MMC read: dev # 19, block # 0, count %u ... %u blocks read: OK",
				   sectsize, sectsize);
	} else {
		/* Decompress data in $encaddr into $decaddr */
		ut_assertok(run_commandf("unzip %zx %zx $filesize", encaddr, decaddr));
		ut_assert_nextline("Uncompressed size: %zu = 0x%zX", size, size);
	}

	/* Input data and compressed-decompressed data */
	ut_asserteq_mem(loadmap, decmap, size);

	ut_assert_console_end();

	unmap_sysmem(loadmap);
	unmap_sysmem(decmap);
	unmap_sysmem(encmap);

	return 0;
}

static int dm_test_cmd_zip_unzip(struct unit_test_state *uts)
{
	int i, ret;

	for (i = 0; i < ARRAY_SIZE(sizes); i++) {
		ret = do_test_cmd_zip_unzip(uts, sizes[i], false);
		if (ret)
			return ret;
	}

	return 0;
}
DM_TEST(dm_test_cmd_zip_unzip, UTF_CONSOLE);

static int bind_mmc19(struct unit_test_state *uts)
{
	struct udevice *dev;
	ofnode root, node;

	/* Enable the mmc19 node for this test */
	root = oftree_root(oftree_default());
	node = ofnode_find_subnode(root, "mmc19");
	ut_assert(ofnode_valid(node));
	ut_assertok(lists_bind_fdt(gd->dm_root, node, &dev, NULL, false));

	return 0;
}

static int dm_test_cmd_zip_gzwrite(struct unit_test_state *uts)
{
	int i, j, ret;

	ut_assertok(bind_mmc19(uts));

	for (i = 0; i < ARRAY_SIZE(sizes); i++) {
		ret = do_test_cmd_zip_unzip(uts, sizes[i], true);
		if (ret)
			return ret;
	}

	/* Test various sizes of decompression chunk sizes */
	for (j = 0; j < ARRAY_SIZE(sizes); j++) {
		env_set_ulong("gzwrite_chunk", sizes[j]);
		for (i = 0; i < ARRAY_SIZE(sizes); i++) {
			ret = do_test_cmd_zip_unzip(uts, sizes[i], true);
			if (ret)
				return ret;
		}
	}

	return 0;
}
DM_TEST(dm_test_cmd_zip_gzwrite, UTF_CONSOLE);

/*
 * Regression test for the case where a decompression input chunk is
 * exhausted at exactly the same time as the write buffer fills up, in
 * which case gzwrite() used to call inflate() again with no input,
 * receive Z_BUF_ERROR back and treat it as a fatal error.
 *
 * Craft a gzip file by hand from two stored (uncompressed) deflate
 * blocks of 1 KiB each, and pick a chunk size that covers exactly the
 * 5 byte header plus payload of the first stored block, so that with a
 * 1 KiB write buffer the first chunk runs out precisely when the write
 * buffer is full.
 */
#define STORED_BLK_HDR_LEN	5	/* deflate stored block header size */
#define STORED_BLK_LEN		SZ_1K	/* payload bytes per stored block */

static int gzwrite_chunk_boundary(struct unit_test_state *uts)
{
	static const u8 gzip_hdr[10] = {
		0x1f, 0x8b,		/* magic */
		0x08,			/* deflate */
		0x00,			/* no flags */
		0x00, 0x00, 0x00, 0x00,	/* mtime */
		0x00,			/* extra flags */
		0x03,			/* OS: unix */
	};
	unsigned long loadaddr = env_get_ulong("loadaddr", 16, 0);
	unsigned long decaddr = loadaddr + SZ_1M;
	u8 raw[2 * STORED_BLK_LEN];
	const size_t rawsize = sizeof(raw);
	unsigned char *gzmap = map_sysmem(loadaddr, sizeof(gzip_hdr) +
					  2 * (STORED_BLK_HDR_LEN +
					       STORED_BLK_LEN) + 8);
	unsigned char *decmap = map_sysmem(decaddr, rawsize);
	struct blk_desc *mmc_dev_desc;
	const u16 len = STORED_BLK_LEN;
	const u16 nlen = ~STORED_BLK_LEN & 0xffff;
	size_t gzlen, cnt;
	u8 *p = gzmap;
	u32 crc;
	int i;

	ut_assertok(bind_mmc19(uts));

	for (i = 0; i < rawsize; i++)
		raw[i] = (i * 251) & 0xff;
	crc = crc32(0, raw, rawsize);

	memcpy(p, gzip_hdr, sizeof(gzip_hdr));
	p += sizeof(gzip_hdr);
	for (i = 0; i < 2; i++) {
		*p++ = (i == 1) ? 0x01 : 0x00;	/* BFINAL on last block */
		*p++ = len & 0xff;		/* LEN */
		*p++ = len >> 8;
		*p++ = nlen & 0xff;		/* NLEN */
		*p++ = nlen >> 8;
		memcpy(p, raw + i * STORED_BLK_LEN, STORED_BLK_LEN);
		p += STORED_BLK_LEN;
	}
	*p++ = crc & 0xff;			/* CRC32, little endian */
	*p++ = (crc >> 8) & 0xff;
	*p++ = (crc >> 16) & 0xff;
	*p++ = (crc >> 24) & 0xff;
	*p++ = rawsize & 0xff;			/* ISIZE, little endian */
	*p++ = (rawsize >> 8) & 0xff;
	*p++ = (rawsize >> 16) & 0xff;
	*p++ = (rawsize >> 24) & 0xff;
	gzlen = p - gzmap;

	ut_assertok(run_commandf("gzwrite mmc " GZ_MMC_STR " %lx %zx %x",
				 loadaddr, gzlen, STORED_BLK_LEN));
	ut_assert_skip_to_line("\t%zu bytes, crc 0x%08x", rawsize, crc);

	ut_asserteq(GZ_MMC_DEV, blk_get_device_by_str("mmc", GZ_MMC_STR,
						      &mmc_dev_desc));
	cnt = rawsize / mmc_dev_desc->blksz;
	ut_assertok(run_commandf("mmc dev %d", GZ_MMC_DEV));
	ut_assert_nextline("switch to partitions #0, OK");
	ut_assert_nextline("mmc19 is current device");

	ut_assertok(run_commandf("mmc read %lx 0 %zx", decaddr, cnt));
	ut_assert_nextline("MMC read: dev # 19, block # 0, count %zu ... %zu blocks read: OK",
			   cnt, cnt);

	ut_asserteq_mem(raw, decmap, rawsize);

	ut_assert_console_end();

	unmap_sysmem(gzmap);
	unmap_sysmem(decmap);

	return 0;
}

static int dm_test_cmd_gzwrite_chunk_boundary(struct unit_test_state *uts)
{
	int ret;

	/* Input chunk: exactly one stored block header plus its payload */
	ut_assertok(env_set_ulong("gzwrite_chunk",
				  STORED_BLK_HDR_LEN + STORED_BLK_LEN));
	ret = gzwrite_chunk_boundary(uts);
	ut_assertok(env_set("gzwrite_chunk", NULL));

	return ret;
}
DM_TEST(dm_test_cmd_gzwrite_chunk_boundary, UTF_CONSOLE);

/* Memory used by the tests below, clear of the addresses other tests take */
#define SRC_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x10000)
#define ENC_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x20000)
#define DEC_ADDR	((ulong)CONFIG_SYS_LOAD_ADDR + 0x30000)
#define SRC_SIZE	0x4000

/**
 * setup_src() - Fill the source region with data which compresses
 *
 * Return: pointer to the source region, or NULL if it is not in memory
 */
static void *setup_src(void)
{
	u8 *srcp;
	int i;

	/* a board which sets no load address cannot provide these regions */
	if (gd->ram_base > SRC_ADDR)
		return NULL;

	srcp = map_sysmem(SRC_ADDR, SRC_SIZE);
	for (i = 0; i < SRC_SIZE; i++)
		srcp[i] = i & 0x1f;

	return srcp;
}

/* Test 'zip' and 'unzip' on data which compresses */
static int cmd_test_zip_base(struct unit_test_state *uts)
{
	void *srcp, *decp;
	ulong clen;

	srcp = setup_src();
	if (!srcp)
		return -EAGAIN;
	decp = map_sysmem(DEC_ADDR, SRC_SIZE);
	memset(decp, '\0', SRC_SIZE);

	/* the size printed is the one left in $filesize */
	ut_assertok(run_commandf("zip %lx %x %lx", SRC_ADDR, SRC_SIZE,
				 ENC_ADDR));
	clen = env_get_hex("filesize", 0);
	ut_assert(clen > 0 && clen < SRC_SIZE);
	ut_assert_nextline("Compressed size: %lu = 0x%lX", clen, clen);
	ut_assert_console_end();

	/* the stream expands to exactly what went in */
	ut_assertok(run_commandf("unzip %lx %lx %x", ENC_ADDR, DEC_ADDR,
				 SRC_SIZE));
	ut_assert_nextline("Uncompressed size: %lu = 0x%lX", (ulong)SRC_SIZE,
			   (ulong)SRC_SIZE);
	ut_assert_console_end();
	ut_asserteq(SRC_SIZE, env_get_hex("filesize", 0));
	ut_asserteq_mem(srcp, decp, SRC_SIZE);

	unmap_sysmem(srcp);
	unmap_sysmem(decp);

	return 0;
}
CMD_TEST(cmd_test_zip_base, UTF_CONSOLE);

/* Test 'zip' with nothing to compress */
static int cmd_test_zip_empty(struct unit_test_state *uts)
{
	void *srcp;

	srcp = setup_src();
	if (!srcp)
		return -EAGAIN;

	ut_assertok(run_commandf("zip %lx 0 %lx", SRC_ADDR, ENC_ADDR));
	ut_assert_nextline("Compressed size: 0 = 0x0");
	ut_assert_console_end();
	ut_asserteq(0, env_get_hex("filesize", ~0));

	unmap_sysmem(srcp);

	return 0;
}
CMD_TEST(cmd_test_zip_empty, UTF_CONSOLE);

/* Test 'zip' with a destination too small to hold the stream */
static int cmd_test_zip_small(struct unit_test_state *uts)
{
	void *srcp;

	srcp = setup_src();
	if (!srcp)
		return -EAGAIN;

	/*
	 * The amount left is however much is unread when the destination
	 * fills up, which depends on how the deflate blocks fall
	 */
	ut_asserteq(1, run_commandf("zip %lx %x %lx 10", SRC_ADDR, SRC_SIZE,
				    ENC_ADDR));
	ut_assert_nextlinen("Deflate need more space to compress left ");
	ut_assert_console_end();

	unmap_sysmem(srcp);

	return 0;
}
CMD_TEST(cmd_test_zip_small, UTF_CONSOLE);

/* Test 'zip' with a bad command line */
static int cmd_test_zip_usage(struct unit_test_state *uts)
{
	/* the destination is required, so two arguments are not enough */
	ut_asserteq(1, run_commandf("zip %lx %x", SRC_ADDR, SRC_SIZE));
	ut_assert_nextline("zip - zip a memory region");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("zip srcaddr srcsize dstaddr [dstsize]");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_zip_usage, UTF_CONSOLE);

/* Test 'unzip' with a destination too small to hold the result */
static int cmd_test_unzip_small(struct unit_test_state *uts)
{
	void *srcp, *decp;

	srcp = setup_src();
	if (!srcp)
		return -EAGAIN;
	decp = map_sysmem(DEC_ADDR, SRC_SIZE);

	ut_assertok(run_commandf("zip %lx %x %lx", SRC_ADDR, SRC_SIZE,
				 ENC_ADDR));
	ut_assert_nextlinen("Compressed size: ");

	/* -5 is zlib's Z_BUF_ERROR, which is where the room runs out */
	ut_asserteq(1, run_commandf("unzip %lx %lx %x", ENC_ADDR, DEC_ADDR,
				    SRC_SIZE / 2));
	ut_assert_nextline("Error: inflate() returned -5");
	ut_assert_console_end();

	unmap_sysmem(srcp);
	unmap_sysmem(decp);

	return 0;
}
CMD_TEST(cmd_test_unzip_small, UTF_CONSOLE);

/* Test 'unzip' on something which is not a gzip stream */
static int cmd_test_unzip_bad(struct unit_test_state *uts)
{
	void *srcp, *decp;

	srcp = setup_src();
	if (!srcp)
		return -EAGAIN;
	decp = map_sysmem(DEC_ADDR, SRC_SIZE);
	memset(decp, '\0', SRC_SIZE);

	/*
	 * The header check looks at the method byte rather than the magic
	 * number, and the pattern has a 2 there
	 */
	ut_asserteq(1, run_commandf("unzip %lx %lx %x", SRC_ADDR, DEC_ADDR,
				    SRC_SIZE));
	ut_assert_nextline("Error: Bad gzipped data");
	ut_assert_console_end();

	/* nothing is written to the destination */
	ut_asserteq(0, *(u8 *)decp);

	unmap_sysmem(srcp);
	unmap_sysmem(decp);

	return 0;
}
CMD_TEST(cmd_test_unzip_bad, UTF_CONSOLE);

/* Test 'unzip' with a bad command line */
static int cmd_test_unzip_usage(struct unit_test_state *uts)
{
	/* the destination is required, so one argument is not enough */
	ut_asserteq(1, run_commandf("unzip %lx", SRC_ADDR));
	ut_assert_nextline("unzip - unzip a memory region");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("unzip srcaddr dstaddr [dstsize]");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_unzip_usage, UTF_CONSOLE);

/* Test 'gzwrite' with a bad command line */
static int cmd_test_gzwrite_usage(struct unit_test_state *uts)
{
	/* the length is required, so four arguments are not enough */
	ut_asserteq(1, run_commandf("gzwrite mmc 0 %lx", ENC_ADDR));
	ut_assert_nextline("gzwrite - unzip and write memory to block device");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextlinen("gzwrite <interface> <dev> <addr> length ");
	ut_assert_skip_to_line("");
	ut_assert_console_end();

	return 0;
}
CMD_TEST(cmd_test_gzwrite_usage, UTF_CONSOLE);
