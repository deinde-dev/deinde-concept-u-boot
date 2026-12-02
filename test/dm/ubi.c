// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for attaching UBI to the sandbox NAND
 */

#include <command.h>
#include <env.h>
#include <malloc.h>
#include <mapmem.h>
#include <mtd.h>
#include <ubi_uboot.h>
#include <dm/test.h>
#include <linux/err.h>
#include <linux/mtd/mtd.h>
#include <linux/string.h>
#include <test/test.h>
#include <test/ut.h>

#define UBI_TEST_MTD	"nand2"

static int ubi_test_erase_peb(struct unit_test_state *uts,
			      struct mtd_info *mtd, u64 off)
{
	struct erase_info ei;

	memset(&ei, 0, sizeof(ei));
	ei.mtd = mtd;
	ei.addr = off;
	ei.len = mtd->erasesize;
	ut_assertok(mtd_erase(mtd, &ei));

	return 0;
}

/*
 * Set data_size in the VID header of LEB 0 of volume 0, with a valid header
 * CRC, by rewriting the PEB that holds it. @peb holds one eraseblock.
 */
static int ubi_test_set_data_size(struct unit_test_state *uts,
				  struct mtd_info *mtd, u8 *peb, u32 data_size)
{
	struct ubi_ec_hdr *ec_hdr = (struct ubi_ec_hdr *)peb;
	struct ubi_vid_hdr *vid_hdr;
	size_t retlen;
	u64 off;

	for (off = 0; off < mtd->size; off += mtd->erasesize) {
		if (mtd_block_isbad(mtd, off))
			continue;
		ut_assertok(mtd_read(mtd, off, mtd->erasesize, &retlen, peb));
		if (be32_to_cpu(ec_hdr->magic) != UBI_EC_HDR_MAGIC)
			continue;
		vid_hdr = (struct ubi_vid_hdr *)
			(peb + be32_to_cpu(ec_hdr->vid_hdr_offset));
		if (be32_to_cpu(vid_hdr->magic) == UBI_VID_HDR_MAGIC &&
		    be32_to_cpu(vid_hdr->vol_id) == 0 &&
		    be32_to_cpu(vid_hdr->lnum) == 0)
			break;
	}
	ut_assert(off < mtd->size);

	vid_hdr->data_size = cpu_to_be32(data_size);
	vid_hdr->hdr_crc = cpu_to_be32(crc32(UBI_CRC32_INIT, vid_hdr,
					     UBI_VID_HDR_SIZE_CRC));

	ut_assertok(ubi_test_erase_peb(uts, mtd, off));
	ut_assertok(mtd_write(mtd, off, mtd->erasesize, &retlen, peb));

	return 0;
}

/* Find the test MTD device and erase it all */
static int ubi_test_erase_mtd(struct unit_test_state *uts,
			      struct mtd_info **mtdp)
{
	struct mtd_info *mtd;
	u64 off;

	mtd_probe_devices();
	mtd = get_mtd_device_nm(UBI_TEST_MTD);
	ut_assert(!IS_ERR_OR_NULL(mtd));
	put_mtd_device(mtd);

	for (off = 0; off < mtd->size; off += mtd->erasesize) {
		if (mtd_block_isbad(mtd, off))
			continue;
		ut_assertok(ubi_test_erase_peb(uts, mtd, off));
	}
	*mtdp = mtd;

	return 0;
}

static int ubi_test_vid_hdr_data_size(struct unit_test_state *uts)
{
	struct mtd_info *mtd;
	int leb_size;
	u8 *buf;

	ut_assertok(ubi_test_erase_mtd(uts, &mtd));

	buf = malloc(mtd->erasesize);
	ut_assertnonnull(buf);

	/* A static volume whose only LEB is full: data_size is the LEB size */
	ut_assertok(ubi_part(UBI_TEST_MTD, NULL));
	leb_size = ubi_devices[0]->leb_size;
	ut_assertok(ubi_create_vol("vol0", leb_size, false, 0, false));
	memset(buf, 0xa5, leb_size);
	ut_assertok(ubi_volume_write("vol0", buf, 0, leb_size));
	ubi_detach();

	/* It attaches again and reads back */
	ut_assertok(ubi_part(UBI_TEST_MTD, NULL));
	memset(buf, 0, leb_size);
	ut_assertok(ubi_volume_read("vol0", buf, 0, leb_size));
	ut_assertnull(memchr_inv(buf, 0xa5, leb_size));
	ubi_detach();

	/* One byte more than the LEB holds is a corrupt header */
	ut_assertok(ubi_test_set_data_size(uts, mtd, buf, leb_size + 1));
	ut_asserteq(-EINVAL, ubi_part(UBI_TEST_MTD, NULL));

	free(buf);

	return 0;
}

static int dm_test_ubi_vid_hdr_data_size(struct unit_test_state *uts)
{
	int ret;

	/* UBI holds the MTD device: release it before and after the test */
	ubi_detach();
	ret = ubi_test_vid_hdr_data_size(uts);
	ubi_detach();

	return ret;
}
DM_TEST(dm_test_ubi_vid_hdr_data_size, UTF_SCAN_FDT | UTF_LIVE_TREE);

/*
 * A static volume with data padding holds less than a LEB in each LEB, so the
 * size of its last LEB is bounded by its usable LEB size, not the LEB size.
 */
static int ubi_test_static_last_leb_size(struct unit_test_state *uts)
{
	struct ubi_mkvol_req req;
	struct ubi_device *ubi;
	struct ubi_volume *vol;
	struct mtd_info *mtd;
	int usable;
	u8 *buf;

	ut_assertok(ubi_test_erase_mtd(uts, &mtd));

	buf = malloc(mtd->erasesize);
	ut_assertnonnull(buf);

	/* One LEB, padded by one min. I/O unit, filled to its usable size */
	ut_assertok(ubi_part(UBI_TEST_MTD, NULL));
	ubi = ubi_devices[0];
	memset(&req, 0, sizeof(req));
	req.vol_id = 0;
	req.vol_type = UBI_STATIC_VOLUME;
	req.alignment = ubi->leb_size - ubi->min_io_size;
	req.bytes = ubi->leb_size - ubi->min_io_size;
	strcpy(req.name, "vol0");
	req.name_len = strlen(req.name);
	ut_assertok(ubi_create_volume(ubi, &req));
	vol = ubi_find_volume("vol0");
	ut_assertnonnull(vol);
	ut_asserteq(ubi->min_io_size, vol->data_pad);
	usable = vol->usable_leb_size;
	ut_asserteq(req.bytes, usable);
	memset(buf, 0xa5, usable);
	ut_assertok(ubi_volume_write("vol0", buf, 0, usable));
	ubi_detach();

	/* It attaches again and reads back */
	ut_assertok(ubi_part(UBI_TEST_MTD, NULL));
	memset(buf, 0, usable);
	ut_assertok(ubi_volume_read("vol0", buf, 0, usable));
	ut_assertnull(memchr_inv(buf, 0xa5, usable));
	ubi_detach();

	/*
	 * One byte more than the usable LEB size still fits in the LEB, so
	 * the VID header is valid, but the volume is not.
	 */
	ut_assertok(ubi_test_set_data_size(uts, mtd, buf, usable + 1));
	ut_asserteq(-EINVAL, ubi_part(UBI_TEST_MTD, NULL));

	free(buf);

	return 0;
}

static int dm_test_ubi_static_last_leb_size(struct unit_test_state *uts)
{
	int ret;

	/* UBI holds the MTD device: release it before and after the test */
	ubi_detach();
	ret = ubi_test_static_last_leb_size(uts);
	ubi_detach();

	return ret;
}
DM_TEST(dm_test_ubi_static_last_leb_size, UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Erase the test device and attach UBI to it with the ubi command */
static int ubi_test_cmd_attach(struct unit_test_state *uts)
{
	struct mtd_info *mtd;

	ut_assertok(ubi_test_erase_mtd(uts, &mtd));
	ut_assertok(run_command("ubi part " UBI_TEST_MTD, 0));

	/* the attach reports the device layout, which is not under test */
	console_record_reset();

	return 0;
}

/* Test the ordinary use of the command: a volume created, listed and removed */
static int ubi_test_cmd_base(struct unit_test_state *uts)
{
	ut_assertok(ubi_test_cmd_attach(uts));

	ut_assertok(run_command("ubi part", 0));
	ut_assert_nextline("Device 0: ubi0, MTD partition " UBI_TEST_MTD);

	/* sizes and volume IDs are hexadecimal */
	ut_assertok(run_command("ubi create vol0 4000", 0));
	ut_assert_nextline("Created dynamic volume vol0 of size 16384");
	ut_assertok(run_command("ubi create vol1 2000 static 5", 0));
	ut_assert_nextline("Created static volume vol1 of size 8192");

	ut_assertok(run_command("ubi list", 0));
	ut_assert_nextline("0: vol0");
	ut_assert_nextline("5: vol1");

	/* check reports through the return value and prints nothing */
	ut_assertok(run_command("ubi check vol0", 0));
	ut_asserteq(1, run_command("ubi check nope", 0));

	ut_assertok(run_command("ubi remove vol0", 0));
	ut_assert_nextline("Removed UBI volume vol0 (id 0)");
	ut_assertok(run_command("ubi list", 0));
	ut_assert_nextline("5: vol1");

	ut_assertok(run_command("ubi detach", 0));
	ut_assert_nextlinen("ubi0: detaching mtd");
	ut_assert_nextlinen("ubi0: mtd");
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_base(struct unit_test_state *uts)
{
	int ret;

	/* UBI holds the MTD device: release it before and after the test */
	ubi_detach();
	ret = ubi_test_cmd_base(uts);
	ubi_detach();

	return ret;
}
DM_TEST(dm_test_ubi_cmd_base, UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Test placing the list of volumes in an environment variable */
static int ubi_test_cmd_list_env(struct unit_test_state *uts)
{
	ut_assertok(ubi_test_cmd_attach(uts));

	/* with no user volume the list is empty, which deletes the variable */
	ut_assertok(run_command("ubi list ubi_vols", 0));
	ut_assertnull(env_get("ubi_vols"));
	ut_assertok(run_command("ubi list -numeric ubi_ids", 0));
	ut_assertnull(env_get("ubi_ids"));

	ut_assertok(run_command("ubi create vol0 2000", 0));
	ut_assert_nextline("Created dynamic volume vol0 of size 8192");
	ut_assertok(run_command("ubi create vol1 2000", 0));
	ut_assert_nextline("Created dynamic volume vol1 of size 8192");

	ut_assertok(run_command("ubi list ubi_vols", 0));
	ut_asserteq_str("vol0 vol1", env_get("ubi_vols"));
	ut_assertok(run_command("ubi list -numeric ubi_ids", 0));
	ut_asserteq_str("0 1", env_get("ubi_ids"));

	/* an unknown flag shows the usage message */
	ut_asserteq(1, run_command("ubi list -bad ubi_vols", 0));
	ut_assert_nextlinen("ubi - ");
	ut_assert_skip_to_line(" type: s[tatic] or d[ynamic] (default=dynamic)");
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_list_env(struct unit_test_state *uts)
{
	int ret;

	ubi_detach();
	ret = ubi_test_cmd_list_env(uts);
	ubi_detach();
	env_set("ubi_vols", NULL);
	env_set("ubi_ids", NULL);

	return ret;
}
DM_TEST(dm_test_ubi_cmd_list_env, UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Test writing a volume from memory and reading it back */
static int ubi_test_cmd_write_read(struct unit_test_state *uts)
{
	const int size = 0x1000;
	ulong src_addr, dst_addr;
	u8 *src, *dst;

	ut_assertok(ubi_test_cmd_attach(uts));

	src = malloc(size);
	ut_assertnonnull(src);
	dst = malloc(size);
	ut_assertnonnull(dst);
	memset(src, 0x5a, size);
	memset(dst, 0, size);
	src_addr = (ulong)map_to_sysmem(src);
	dst_addr = (ulong)map_to_sysmem(dst);

	ut_assertok(run_command("ubi create vol0 2000 static", 0));
	ut_assert_nextline("Created static volume vol0 of size 8192");

	ut_assertok(run_commandf("ubi write %lx vol0 %x", src_addr, size));
	ut_assert_nextline("%d bytes written to volume vol0", size);

	ut_assertok(run_commandf("ubi read %lx vol0 %x", dst_addr, size));
	ut_assert_nextline("%d bytes read from volume vol0 to 0x%lx", size,
			   dst_addr);
	ut_asserteq_mem(src, dst, size);
	ut_asserteq_str("1000", env_get("filesize"));

	/* a read with no size gives everything the volume holds */
	memset(dst, 0, size);
	ut_assertok(run_commandf("ubi read %lx vol0", dst_addr));
	ut_assert_nextline("No size specified -> Using max size (%d)", size);
	ut_assert_nextline("%d bytes read from volume vol0 to 0x%lx", size,
			   dst_addr);
	ut_asserteq_mem(src, dst, size);

	/* the volume must exist before either can run */
	ut_asserteq(1, run_commandf("ubi write %lx nope %x", src_addr, size));
	ut_assert_nextline("Volume nope not found!");
	ut_asserteq(1, run_commandf("ubi read %lx nope %x", dst_addr, size));
	ut_assert_nextline("Volume nope not found!");

	free(dst);
	free(src);
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_write_read(struct unit_test_state *uts)
{
	char *filesize;
	int ret;

	/* the read sets 'filesize', which later tests rely on */
	filesize = env_get("filesize");
	if (filesize)
		filesize = strdup(filesize);

	ubi_detach();
	ret = ubi_test_cmd_write_read(uts);
	ubi_detach();

	env_set("filesize", filesize);
	free(filesize);

	return ret;
}
DM_TEST(dm_test_ubi_cmd_write_read,
	UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Test writing a volume in pieces */
static int ubi_test_cmd_write_part(struct unit_test_state *uts)
{
	const int leb = 0x1c00;
	ulong src_addr, dst_addr;
	u8 *src, *dst;

	ut_assertok(ubi_test_cmd_attach(uts));

	src = malloc(leb);
	ut_assertnonnull(src);
	dst = malloc(2 * leb);
	ut_assertnonnull(dst);
	memset(src, 0xa5, leb);
	memset(dst, 0, 2 * leb);
	src_addr = (ulong)map_to_sysmem(src);
	dst_addr = (ulong)map_to_sysmem(dst);

	ut_assertok(run_commandf("ubi create vol0 %x static", 2 * leb));
	ut_assert_nextline("Created static volume vol0 of size %d", 2 * leb);

	/* the first piece gives the full size of the update */
	ut_assertok(run_commandf("ubi write.part %lx vol0 %x %x", src_addr, leb,
				 2 * leb));
	ut_assert_nextline("%d bytes written to volume vol0", leb);
	ut_assertok(run_commandf("ubi write.part %lx vol0 %x", src_addr, leb));
	ut_assert_nextline("%d bytes written to volume vol0", leb);

	ut_assertok(run_commandf("ubi read %lx vol0", dst_addr));
	ut_assert_nextline("No size specified -> Using max size (%d)",
			   2 * leb);
	ut_assert_nextline("%d bytes read from volume vol0 to 0x%lx", 2 * leb,
			   dst_addr);
	ut_asserteq_mem(src, dst, leb);
	ut_asserteq_mem(src, dst + leb, leb);

	free(dst);
	free(src);
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_write_part(struct unit_test_state *uts)
{
	char *filesize;
	int ret;

	filesize = env_get("filesize");
	if (filesize)
		filesize = strdup(filesize);

	ubi_detach();
	ret = ubi_test_cmd_write_part(uts);
	ubi_detach();

	env_set("filesize", filesize);
	free(filesize);

	return ret;
}
DM_TEST(dm_test_ubi_cmd_write_part,
	UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Test the skip-check flag and renaming a volume */
static int ubi_test_cmd_flags(struct unit_test_state *uts)
{
	struct ubi_volume *vol;

	ut_assertok(ubi_test_cmd_attach(uts));

	ut_assertok(run_command("ubi create vol0 2000 static 0 --skipcheck",
				0));
	ut_assert_nextline("Created static volume vol0 of size 8192");
	vol = ubi_find_volume("vol0");
	ut_assertnonnull(vol);
	ut_asserteq(1, vol->skip_check);

	ut_assertok(run_command("ubi skipcheck vol0 off", 0));
	ut_assert_nextline("Cleared skip_check on volume vol0");
	ut_asserteq(0, vol->skip_check);
	ut_assertok(run_command("ubi skipcheck vol0 on", 0));
	ut_assert_nextline("Set skip_check on volume vol0");
	ut_asserteq(1, vol->skip_check);

	if (IS_ENABLED(CONFIG_CMD_UBI_RENAME)) {
		ut_assertok(run_command("ubi rename vol0 vol1", 0));
		ut_assert_nextline("UBI volume vol0 renamed to vol1");
		ut_assertnull(ubi_find_volume("vol0"));
		ut_assertok(run_command("ubi list", 0));
		ut_assert_nextline("0: vol1");

		/* the old name must exist and the new one must not */
		ut_asserteq(1, run_command("ubi rename vol0 vol2", 0));
		ut_assert_nextline("Volume vol0 not found!");
		ut_asserteq(1, run_command("ubi rename vol1 vol1", 0));
		ut_assert_nextline("ubi_rename_vol: volume vol1 already exist");
	}
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_flags(struct unit_test_state *uts)
{
	int ret;

	ubi_detach();
	ret = ubi_test_cmd_flags(uts);
	ubi_detach();

	return ret;
}
DM_TEST(dm_test_ubi_cmd_flags, UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);

/* Test the error paths which do not need a volume */
static int ubi_test_cmd_err(struct unit_test_state *uts)
{
	/* every sub-command but part needs a device */
	ut_asserteq(1, run_command("ubi info", 0));
	ut_assert_nextline("Error, no UBI device selected!");
	ut_asserteq(1, run_command("ubi part", 0));
	ut_assert_nextline("Error, no UBI device selected!");

	/* skip the lines the first MTD probe prints for each flash found */
	ut_asserteq(1, run_command("ubi part nosuch", 0));
	ut_assert_skip_to_line("Partition nosuch not found!");

	ut_assertok(ubi_test_cmd_attach(uts));

	/* attaching the partition which is attached already does nothing */
	ut_assertok(run_command("ubi part " UBI_TEST_MTD, 0));
	ut_assert_nextline("UBI partition '" UBI_TEST_MTD "' already selected");

	ut_asserteq(1, run_command("ubi remove nope", 0));
	ut_assert_nextline("Volume nope not found!");
	ut_asserteq(1, run_command("ubi skipcheck nope on", 0));
	ut_assert_nextline("Volume nope not found!");

	/* a volume name is required */
	ut_asserteq(1, run_command("ubi check", 0));
	ut_assert_nextline("Error, no volume name passed");
	ut_assert_nextlinen("ubi - ");
	ut_assert_skip_to_line(" type: s[tatic] or d[ynamic] (default=dynamic)");
	ut_assert_console_end();

	return 0;
}

static int dm_test_ubi_cmd_err(struct unit_test_state *uts)
{
	int ret;

	ubi_detach();
	ret = ubi_test_cmd_err(uts);
	ubi_detach();

	return ret;
}
DM_TEST(dm_test_ubi_cmd_err, UTF_CONSOLE | UTF_SCAN_FDT | UTF_LIVE_TREE);
