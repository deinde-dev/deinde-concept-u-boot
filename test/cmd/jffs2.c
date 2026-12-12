// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the fsload, fsls and fsinfo commands
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <env.h>
#include <image.h>
#include <mapmem.h>
#include <jffs2/jffs2.h>
#include <test/cmd.h>
#include <test/ut.h>
#include <u-boot/crc.h>
#include <linux/stat.h>

/* Erase-block size of nand0, the chip the image is written to */
#define NAND_ERASE	0x2000

/*
 * Where the JFFS2 partition sits on nand0. The nand tests work at the bottom
 * of the chip, so take the single erase block at the top
 */
#define PART_OFFSET	0x3fe000
#define PART_SIZE	NAND_ERASE

/* Where the image is assembled, and where fsload reads a file back to */
#define IMAGE_ADDR	0x1000000
#define LOAD_ADDR	0x1100000

/* The one file the image holds */
#define FILE_NAME	"hello"
#define FILE_DATA	"Hello, JFFS2!\n"
#define FILE_SIZE	(sizeof(FILE_DATA) - 1)

/* A name which the image does not hold */
#define MISSING_NAME	"nope"

/* Inode numbers: 1 is the root directory, so the file takes the next one */
#define ROOT_INO	1
#define FILE_INO	2

/*
 * A fixed modification time, so that the listing reads the same on every run.
 * FILE_DATE is the date the listing shows for it
 */
#define FILE_MTIME	0x68ba1000
#define FILE_DATE	"Thu Sep 04 22:17:36 2025"

/*
 * What the scan prints as it reads the partition. It puts a dot down for each
 * hundred directory entries and backspaces over the trailing spaces when it
 * finishes, so those control characters are part of the line
 */
#define SCAN_LINE	"Scanning JFFS2 FS:   \b\b.  \b\b done."

/**
 * add_dirent() - Add a directory entry to the image
 *
 * @base: Start of the image
 * @off: Offset to write the node at
 * @pino: Inode number of the directory holding the entry
 * @ino: Inode number the entry names
 * @name: Name of the entry
 * @type: Type of the entry (DT_REG, DT_DIR, ...)
 * Return: Number of bytes the node occupies, including its padding
 */
static uint add_dirent(void *base, uint off, u32 pino, u32 ino,
		       const char *name, u8 type)
{
	struct jffs2_raw_dirent *dir = base + off;
	uint nsize = strlen(name);
	uint totlen = sizeof(*dir) + nsize;

	memset(dir, 0, totlen);
	dir->magic = JFFS2_MAGIC_BITMASK;
	dir->nodetype = JFFS2_NODETYPE_DIRENT;
	dir->totlen = totlen;
	dir->hdr_crc = crc32_no_comp(0, (u8 *)dir,
				     sizeof(struct jffs2_unknown_node) - 4);
	dir->pino = pino;
	dir->version = 1;
	dir->ino = ino;
	dir->mctime = FILE_MTIME;
	dir->nsize = nsize;
	dir->type = type;
	memcpy(dir->name, name, nsize);

	/* the last two fields of the node are its CRCs, hence the -8 */
	dir->node_crc = crc32_no_comp(0, (u8 *)dir, sizeof(*dir) - 8);
	dir->name_crc = crc32_no_comp(0, dir->name, nsize);

	return ALIGN(totlen, 4);
}

/**
 * add_inode() - Add an inode and its (uncompressed) data to the image
 *
 * @base: Start of the image
 * @off: Offset to write the node at
 * @ino: Inode number
 * @mode: File mode, e.g. S_IFREG | 0644
 * @data: Data the inode holds
 * @size: Number of bytes of data
 * Return: Number of bytes the node occupies, including its padding
 */
static uint add_inode(void *base, uint off, u32 ino, u32 mode,
		      const void *data, uint size)
{
	struct jffs2_raw_inode *node = base + off;
	uint totlen = sizeof(*node) + size;

	memset(node, 0, totlen);
	node->magic = JFFS2_MAGIC_BITMASK;
	node->nodetype = JFFS2_NODETYPE_INODE;
	node->totlen = totlen;
	node->hdr_crc = crc32_no_comp(0, (u8 *)node,
				      sizeof(struct jffs2_unknown_node) - 4);
	node->ino = ino;
	node->version = 1;
	node->mode = mode;
	node->isize = size;
	node->atime = FILE_MTIME;
	node->mtime = FILE_MTIME;
	node->ctime = FILE_MTIME;
	node->csize = size;
	node->dsize = size;
	node->compr = JFFS2_COMPR_NONE;
	memcpy(node + 1, data, size);
	node->data_crc = crc32_no_comp(0, (u8 *)(node + 1), size);
	node->node_crc = crc32_no_comp(0, (u8 *)node, sizeof(*node) - 8);

	return ALIGN(totlen, 4);
}

/**
 * write_image() - Build a JFFS2 image and write it to the nand0 partition
 *
 * The image holds a single regular file in the root directory. It is small
 * enough to build in memory, so no host tool is needed to make it, and it is
 * then written to the chip with the nand command.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int write_image(struct unit_test_state *uts)
{
	void *base;
	uint off = 0;

	base = map_sysmem(IMAGE_ADDR, PART_SIZE);

	/* an erased chip reads as all ones, so pad the block with them */
	memset(base, 0xff, PART_SIZE);
	off += add_dirent(base, off, ROOT_INO, FILE_INO, FILE_NAME, DT_REG);
	add_inode(base, off, FILE_INO, S_IFREG | 0644, FILE_DATA, FILE_SIZE);
	unmap_sysmem(base);

	ut_assertok(run_command("nand device 0", 0));
	console_record_reset();

	ut_assertok(run_commandf("nand erase %x %x", PART_OFFSET, PART_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("NAND erase: device 0 offset 0x%x, size 0x%x",
			   PART_OFFSET, PART_SIZE);
	ut_assert_nextline("\rErasing at 0x%x -- 100%% complete.",
			   PART_OFFSET);
	ut_assert_nextline("OK");
	ut_assert_console_end();

	ut_assertok(run_commandf("nand write %x %x %x", IMAGE_ADDR,
				 PART_OFFSET, PART_SIZE));
	ut_assert_nextline_empty();
	ut_assert_nextline("NAND write: device 0 offset 0x%x, size 0x%x",
			   PART_OFFSET, PART_SIZE);
	ut_assert_nextline(" %d bytes written: OK", PART_SIZE);
	ut_assert_console_end();

	return 0;
}

/**
 * setup_part() - Write the image and point the commands at it
 *
 * The filesystem caches the result of its scan in the partition, and keeps it
 * for as long as the partition exists, so clear the partition table out first.
 * Each test then starts with nothing scanned and its first command prints
 * SCAN_LINE, whichever order the tests run in.
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int setup_part(struct unit_test_state *uts)
{
	char parts[64];

	ut_assertok(write_image(uts));

	snprintf(parts, sizeof(parts), "mtdparts=nand0:%#x@%#x(jffs2)",
		 PART_SIZE, PART_OFFSET);
	ut_assertok(env_set("mtdids", "nand0=nand0"));
	ut_assertok(env_set("partition", "nand0,0"));

	ut_assertok(env_set("mtdparts", NULL));
	ut_asserteq(1, run_command("fsls", 0));
	console_record_reset();

	ut_assertok(env_set("mtdparts", parts));

	return 0;
}

/**
 * restore_env() - Drop the partition table the test set up
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int restore_env(struct unit_test_state *uts)
{
	ut_assertok(env_set("mtdids", NULL));
	ut_assertok(env_set("mtdparts", NULL));
	ut_assertok(env_set("partition", NULL));
	ut_assertok(env_set("filesize", NULL));

	return 0;
}

/* Test the filesystem statistics of the image */
static int cmd_test_fsinfo_base(struct unit_test_state *uts)
{
	static const char *const compr[] = {
		"NONE", "ZERO", "RTIME", "RUBINMIPS", "COPY", "DYNRUBIN",
		"ZLIB",
	};
	int i;

	ut_assertok(setup_part(uts));

	ut_assertok(run_command("fsinfo", 0));
	ut_assert_nextline("### filesystem type is JFFS2");
	ut_assert_nextline(SCAN_LINE);

	/* the one fragment is uncompressed, so only NONE has anything in it */
	for (i = 0; i < ARRAY_SIZE(compr); i++) {
		uint count = i ? 0 : 1;

		ut_assert_nextline("Compression: %s", compr[i]);
		ut_assert_nextline("\tfrag count: %d", count);
		ut_assert_nextline("\tcompressed sum: %d",
				   count * (uint)FILE_SIZE);
		ut_assert_nextline("\tuncompressed sum: %d",
				   count * (uint)FILE_SIZE);
	}
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsinfo_base, UTF_CONSOLE);

/* Test that fsinfo refuses an argument */
static int cmd_test_fsinfo_usage(struct unit_test_state *uts)
{
	ut_assertok(setup_part(uts));

	ut_asserteq(1, run_command("fsinfo extra", 0));
	ut_assert_nextline("fsinfo - print information about filesystems");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");

	/* the command has no arguments, so the usage line ends in a space */
	ut_assert_nextlinen("fsinfo");
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsinfo_usage, UTF_CONSOLE);

/* Test loading the file from the image */
static int cmd_test_fsload_base(struct unit_test_state *uts)
{
	ulong old_addr = image_load_addr;
	void *buf;

	ut_assertok(setup_part(uts));

	ut_assertok(run_commandf("fsload %x %s", LOAD_ADDR, FILE_NAME));
	ut_assert_nextline("### JFFS2 loading '%s' to 0x%lx", FILE_NAME,
			   (ulong)LOAD_ADDR);
	ut_assert_nextline(SCAN_LINE);
	ut_assert_nextline("### JFFS2 load complete: %d bytes loaded to 0x%lx",
			   (int)FILE_SIZE, (ulong)LOAD_ADDR);
	ut_assert_console_end();

	buf = map_sysmem(LOAD_ADDR, FILE_SIZE);
	ut_asserteq_mem(FILE_DATA, buf, FILE_SIZE);
	unmap_sysmem(buf);

	ut_asserteq(FILE_SIZE, env_get_hex("filesize", 0));

	/* the command takes the address it was given as the new default */
	ut_asserteq(LOAD_ADDR, image_load_addr);
	image_load_addr = old_addr;

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsload_base, UTF_CONSOLE);

/* Test that fsload says so when the file is not there */
static int cmd_test_fsload_missing(struct unit_test_state *uts)
{
	ulong old_addr = image_load_addr;

	ut_assertok(setup_part(uts));

	ut_asserteq(1, run_commandf("fsload %x %s", LOAD_ADDR, MISSING_NAME));
	ut_assert_nextline("### JFFS2 loading '%s' to 0x%lx", MISSING_NAME,
			   (ulong)LOAD_ADDR);
	ut_assert_nextline(SCAN_LINE);
	ut_assert_nextline("find_inode failed for name=%s", MISSING_NAME);
	ut_assert_nextline("load: Failed to find inode");
	ut_assert_nextline("### JFFS2 LOAD ERROR<0> for %s!", MISSING_NAME);
	ut_assert_console_end();

	image_load_addr = old_addr;

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsload_missing, UTF_CONSOLE);

/* Test that the commands say so when no partition is set up */
static int cmd_test_fsload_nopart(struct unit_test_state *uts)
{
	ut_assertok(setup_part(uts));
	ut_assertok(env_set("mtdparts", NULL));

	/* each of the three stops in mtdparts_init(), which says why */
	ut_asserteq(1, run_command("fsinfo", 0));
	ut_assert_nextline("mtdparts variable not set, see 'help mtdparts'");
	ut_assert_console_end();

	ut_asserteq(1, run_command("fsls", 0));
	ut_assert_nextline("mtdparts variable not set, see 'help mtdparts'");
	ut_assert_console_end();

	ut_asserteq(1, run_commandf("fsload %x %s", LOAD_ADDR, FILE_NAME));
	ut_assert_nextline("mtdparts variable not set, see 'help mtdparts'");
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsload_nopart, UTF_CONSOLE);

/* Test that the commands refuse an option, having none */
static int cmd_test_fsls_opt(struct unit_test_state *uts)
{
	ut_assertok(setup_part(uts));

	ut_asserteq(1, run_command("fsls -x", 0));
	ut_assert_nextline("fsls - list files in a directory (default /)");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fsls [ directory ]");
	ut_assert_console_end();

	ut_asserteq(1, run_command("fsload -x", 0));
	ut_assert_nextline("fsload - load binary file from a filesystem image");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline("fsload [ off ] [ filename ]");
	ut_assert_nextline("    - load binary file from flash bank");
	ut_assert_nextline("      with offset 'off'");
	ut_assert_console_end();

	ut_asserteq(1, run_command("fsinfo -x", 0));
	ut_assert_nextline("fsinfo - print information about filesystems");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextlinen("fsinfo");
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsls_opt, UTF_CONSOLE);

/* Test listing the root directory of the image */
static int cmd_test_fsls_base(struct unit_test_state *uts)
{
	ut_assertok(setup_part(uts));

	ut_assertok(run_command("fsls", 0));
	ut_assert_nextline(SCAN_LINE);
	ut_assert_nextline(" -rw-r--r-- %8d %s %s", (int)FILE_SIZE, FILE_DATE,
			   FILE_NAME);
	ut_assert_console_end();

	/* the default directory is the root, so an explicit / is the same */
	ut_assertok(run_command("fsls /", 0));
	ut_assert_nextline(" -rw-r--r-- %8d %s %s", (int)FILE_SIZE, FILE_DATE,
			   FILE_NAME);
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsls_base, UTF_CONSOLE);

/* Test that fsls says so when the directory is not there */
static int cmd_test_fsls_missing(struct unit_test_state *uts)
{
	ut_assertok(setup_part(uts));

	ut_asserteq(1, run_commandf("fsls /%s", MISSING_NAME));
	ut_assert_nextline(SCAN_LINE);
	ut_assert_nextline("find_inode failed for name=%s", MISSING_NAME);
	ut_assert_nextline("ls: Failed to scan jffs2 file structure");
	ut_assert_console_end();

	ut_assertok(restore_env(uts));

	return 0;
}
CMD_TEST(cmd_test_fsls_missing, UTF_CONSOLE);
