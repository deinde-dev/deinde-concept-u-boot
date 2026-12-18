// SPDX-License-Identifier: GPL-2.0+
/*
 * Test the EFI file protocol
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <blk.h>
#include <efi_loader.h>
#include <file.h>
#include <fs_common.h>
#include <malloc.h>
#include <vfs.h>
#include <test/lib.h>
#include <test/test.h>
#include <test/ut.h>

/**
 * open_file() - Open a file relative to a directory
 *
 * @dir: Directory handle
 * @name: Path of the file
 * @mode: EFI_FILE_MODE_... flags
 * @fhp: Returns the file handle
 * Return: EFI status
 */
static efi_status_t open_file(struct efi_file_handle *dir, const u16 *name,
			      u64 mode, struct efi_file_handle **fhp)
{
	return efi_file_open_int(dir, fhp, (u16 *)name, mode, 0);
}

/**
 * dir_has() - Check whether a directory has an entry
 *
 * @dir: Directory handle, positioned at its start
 * @name: Name to look for
 * Return: true if found
 */
static bool dir_has(struct efi_file_handle *dir, const u16 *name)
{
	struct efi_file_info *info;
	efi_uintn_t size;
	bool found = false;
	char buf[256];

	info = (struct efi_file_info *)buf;
	do {
		size = sizeof(buf);
		if (efi_file_read_int(dir, &size, info) != EFI_SUCCESS)
			return false;
		if (size && !u16_strcmp(info->file_name, name))
			found = true;
	} while (size);

	return found;
}

/* Test that the file protocol uses the VFS when the partition is mounted */
static int lib_test_efi_file_vfs(struct unit_test_state *uts)
{
	struct efi_simple_file_system_protocol *sfs;
	struct efi_file_handle *root, *fh, *dir;
	char path[FILE_MAX_PATH_LEN];
	struct fs_dirent dent;
	struct blk_desc *desc;
	efi_uintn_t size;
	char buf[10];
	long actual;

	if (!IS_ENABLED(CONFIG_VFS) || !IS_ENABLED(CONFIG_FS_RAMFS))
		return -EAGAIN;

	/* This needs sandbox's mmc1 image with its extlinux directory */
	if (!IS_ENABLED(CONFIG_SANDBOX))
		return -EAGAIN;

	ut_assertok(vfs_init());
	desc = blk_get_devnum_by_uclass_id(UCLASS_MMC, 1);
	ut_assertnonnull(desc);
	ut_asserteq(EFI_SUCCESS,
		    efi_create_simple_file_system(desc, 1, NULL, &sfs));
	ut_asserteq(EFI_SUCCESS, efi_open_volume_int(sfs, &root));

	/* not mounted, so this uses the legacy filesystem layer */
	ut_asserteq(EFI_SUCCESS, open_file(root, u"\\extlinux\\extlinux.conf",
					   EFI_FILE_MODE_READ, &fh));
	ut_asserteq(EFI_SUCCESS, efi_file_close_int(fh));

	/*
	 * Mount the partition, with a ramfs over its extlinux/ directory. The
	 * file protocol now sees the ramfs, which shows that it uses the VFS.
	 * This also avoids writing to the partition.
	 */
	ut_assertok(vfs_mount_blk(desc, 1, path, sizeof(path)));
	ut_asserteq_str("/mnt/mmc1.1", path);
	ut_assertok(fs_mount_nodev("ramfs", "/mnt/mmc1.1/extlinux"));
	ut_asserteq_64(EFI_NOT_FOUND, open_file(root, u"\\extlinux\\extlinux.conf",
						EFI_FILE_MODE_READ, &fh));

	/* create a file and write to it */
	ut_asserteq(EFI_SUCCESS,
		    open_file(root, u"\\extlinux\\new.txt",
			      EFI_FILE_MODE_READ | EFI_FILE_MODE_WRITE |
			      EFI_FILE_MODE_CREATE, &fh));
	size = 5;
	ut_asserteq(EFI_SUCCESS, EFI_CALL(fh->write(fh, &size, "hello")));
	ut_asserteq(5, size);
	ut_asserteq(EFI_SUCCESS, efi_file_close_int(fh));
	ut_assertok(vfs_read_file("/mnt/mmc1.1/extlinux/new.txt", buf, 0, 5,
				  &actual));
	ut_asserteq(5, actual);
	ut_asserteq_mem("hello", buf, 5);

	/* read part of it back, then try to read past the end */
	ut_asserteq(EFI_SUCCESS, open_file(root, u"\\extlinux\\new.txt",
					   EFI_FILE_MODE_READ, &fh));
	ut_asserteq(EFI_SUCCESS, efi_file_setpos_int(fh, 1));
	size = 3;
	ut_asserteq(EFI_SUCCESS, efi_file_read_int(fh, &size, buf));
	ut_asserteq(3, size);
	ut_asserteq_mem("ell", buf, 3);
	size = sizeof(buf);
	ut_asserteq(EFI_SUCCESS, efi_file_read_int(fh, &size, buf));
	ut_asserteq(1, size);
	ut_asserteq('o', *buf);
	size = sizeof(buf);
	ut_asserteq(EFI_SUCCESS, efi_file_read_int(fh, &size, buf));
	ut_asserteq(0, size);
	ut_asserteq(EFI_SUCCESS, efi_file_size(fh, &size));
	ut_asserteq(5, size);
	ut_asserteq(EFI_SUCCESS, efi_file_close_int(fh));

	/* list the directory, then list it again after rewinding */
	ut_asserteq(EFI_SUCCESS, open_file(root, u"\\extlinux",
					   EFI_FILE_MODE_READ, &dir));
	ut_assert(dir_has(dir, u"new.txt"));
	ut_asserteq(EFI_SUCCESS, efi_file_setpos_int(dir, 0));
	ut_assert(dir_has(dir, u"new.txt"));
	ut_asserteq(EFI_SUCCESS, efi_file_close_int(dir));

	/* delete the file */
	ut_asserteq(EFI_SUCCESS, open_file(root, u"\\extlinux\\new.txt",
					   EFI_FILE_MODE_READ |
					   EFI_FILE_MODE_WRITE, &fh));
	ut_asserteq(EFI_SUCCESS, EFI_CALL(fh->delete(fh)));
	ut_asserteq(-ENOENT, vfs_stat("/mnt/mmc1.1/extlinux/new.txt", &dent));

	ut_asserteq(EFI_SUCCESS, efi_file_close_int(root));
	free(sfs);
	ut_assertok(vfs_umount_path(vfs_root(), "/mnt/mmc1.1/extlinux"));
	ut_assertok(vfs_umount_path(vfs_root(), "/mnt/mmc1.1"));

	return 0;
}
LIB_TEST(lib_test_efi_file_vfs, UTF_DM | UTF_SCAN_FDT | UTF_CONSOLE);
