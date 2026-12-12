// SPDX-License-Identifier: GPL-2.0+
/*
 * Test for resolving root=UUID= in the kernel command line
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <env.h>
#include <fdt_support.h>
#include <fs_legacy.h>
#include <part.h>
#include <u-boot/uuid.h>
#include <linux/libfdt.h>
#include <test/ut.h>
#include "bootstd_common.h"

/* Size of the devicetree used to hold /chosen */
#define FDT_SIZE	4096

/**
 * check_bootargs() - Check the bootargs which fdt_chosen() writes
 *
 * @uts: Test state
 * @fdt: Buffer for the devicetree, FDT_SIZE bytes
 * @args: Value for the bootargs environment variable
 * @expect: Expected value of /chosen/bootargs
 * Return: 0 if OK, -ve on error
 */
static int check_bootargs(struct unit_test_state *uts, void *fdt,
			  const char *args, const char *expect)
{
	int node;

	ut_assertok(fdt_create_empty_tree(fdt, FDT_SIZE));
	ut_assertok(env_set("bootargs", args));
	ut_assertok(fdt_chosen(fdt));
	node = fdt_path_offset(fdt, "/chosen");
	ut_assert(node >= 0);
	ut_asserteq_str(expect, fdt_getprop(fdt, node, "bootargs", NULL));

	return 0;
}

/* Test that root=UUID= is rewritten to the partition UUID */
static int bootstd_test_root_uuid(struct unit_test_state *uts)
{
	char fsid[UUID_STR_LEN + 1], args[200], expect[200];
	struct disk_partition info;
	struct blk_desc *desc;
	char fdt[FDT_SIZE];

	/* the second partition of mmc1 holds an ext4 filesystem */
	desc = blk_get_devnum_by_uclass_id(UCLASS_MMC, 1);
	ut_assertnonnull(desc);
	ut_assertok(part_get_info(desc, 2, &info));
	ut_assertok(fs_set_blk_dev_with_part(desc, 2));
	ut_assertok(fs_uuid(fsid));
	fs_close();

	snprintf(args, sizeof(args), "console=ttyS0 root=UUID=%s ro", fsid);
	snprintf(expect, sizeof(expect), "console=ttyS0 root=PARTUUID=%s ro",
		 disk_partition_uuid(&info));
	ut_assertok(check_bootargs(uts, fdt, args, expect));
	ut_assert_nextline("Resolving root=UUID=%s to PARTUUID=%s", fsid,
			   disk_partition_uuid(&info));
	ut_assert_console_end();

	/* the argument may come first */
	snprintf(args, sizeof(args), "root=UUID=%s", fsid);
	snprintf(expect, sizeof(expect), "root=PARTUUID=%s",
		 disk_partition_uuid(&info));
	ut_assertok(check_bootargs(uts, fdt, args, expect));
	ut_assert_nextline("Resolving root=UUID=%s to PARTUUID=%s", fsid,
			   disk_partition_uuid(&info));
	ut_assert_console_end();

	/* the tag must start a word */
	snprintf(args, sizeof(args), "xroot=UUID=%s", fsid);
	ut_assertok(check_bootargs(uts, fdt, args, args));
	ut_assert_console_end();

	/* a UUID which no filesystem has is left alone */
	ut_assertok(check_bootargs(uts, fdt,
				   "root=UUID=00000000-1111-2222-3333-444444444444",
				   "root=UUID=00000000-1111-2222-3333-444444444444"));
	ut_assert_console_end();

	/* so is a command line with no root=UUID= */
	ut_assertok(check_bootargs(uts, fdt, "root=/dev/mmcblk0p2 ro",
				   "root=/dev/mmcblk0p2 ro"));
	ut_assert_console_end();

	ut_assertok(env_set("bootargs", NULL));

	return 0;
}
BOOTSTD_TEST(bootstd_test_root_uuid, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);
