// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the filesystem held in memory
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <dir.h>
#include <dm.h>
#include <file.h>
#include <fs.h>
#include <fs_legacy.h>
#include <ramfs.h>
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dm/root.h>
#include <dm/test.h>
#include <test/ut.h>

/* Create, probe and mount a new ramfs */
static int new_ramfs(struct unit_test_state *uts, struct udevice **devp)
{
	struct udevice *dev;

	ut_assertok(device_bind_driver(dm_root(), "ramfs", "ramfs", &dev));
	ut_assertok(device_probe(dev));
	ut_assertok(fs_mount(dev));
	*devp = dev;

	return 0;
}

/* Write a file in a directory */
static int write_file(struct unit_test_state *uts, struct udevice *dir,
		      const char *leaf, const char *data)
{
	struct udevice *fil;

	ut_assertok(dir_open_file(dir, leaf, DIR_O_WRONLY, &fil));
	ut_asserteq(strlen(data), file_write_at(fil, data, 0, strlen(data)));
	ut_assertok(file_close(fil));

	return 0;
}

/* Check the contents of a file in a directory */
static int check_file(struct unit_test_state *uts, struct udevice *dir,
		      const char *leaf, const char *expect)
{
	struct udevice *fil;
	char buf[64];
	long len;

	ut_assertok(dir_open_file(dir, leaf, DIR_O_RDONLY, &fil));
	len = file_read_at(fil, buf, 0, sizeof(buf) - 1);
	ut_assert(len >= 0);
	buf[len] = '\0';
	ut_asserteq_str(expect, buf);
	ut_assertok(file_close(fil));

	return 0;
}

/* Test files and directories in a ramfs */
static int dm_test_ramfs_base(struct unit_test_state *uts)
{
	struct fs_dir_stream *strm;
	struct udevice *dev, *dir;
	struct fs_statfs stats;
	struct fs_dirent dent;
	struct udevice *fil;
	struct ramfs *rfs;

	ut_assertok(new_ramfs(uts, &dev));
	rfs = dev_get_priv(dev);
	ut_asserteq(-EISCONN, fs_mount(dev));

	/* The root starts out empty */
	ut_assertok(fs_lookup_dir(dev, "", &dir));
	ut_assertok(dir_open(dir, &strm));
	ut_asserteq(-ENOENT, dir_read(dir, strm, &dent));
	ut_assertok(dir_close(dir, strm));

	ut_assertok(fs_do_mkdir(dev, "sub"));
	ut_asserteq(-EEXIST, fs_do_mkdir(dev, "sub"));
	ut_asserteq(-ENOENT, fs_do_mkdir(dev, "nodir/sub"));
	ut_assertok(fs_do_mkdir(dev, "/sub/deeper/"));

	ut_assertok(write_file(uts, dir, "file", "hello"));
	ut_assertok(check_file(uts, dir, "file", "hello"));
	ut_asserteq(5, rfs->used);

	/* a partly used block counts as used */
	ut_assertok(fs_do_statfs(dev, &stats));
	ut_asserteq(1024, stats.bsize);
	ut_asserteq(1, stats.blocks - stats.bfree);

	/* Writing again replaces the contents */
	ut_assertok(write_file(uts, dir, "file", "bye"));
	ut_assertok(check_file(uts, dir, "file", "bye"));
	ut_asserteq(3, rfs->used);

	/* Writing beyond the end leaves zeroes in the gap */
	ut_assertok(dir_open_file(dir, "file", DIR_O_RDWR, &fil));
	ut_asserteq(2, file_write_at(fil, "!!", 5, 2));
	ut_assertok(file_close(fil));
	ut_asserteq(7, rfs->used);

	ut_assertok(dir_open(dir, &strm));
	ut_assertok(dir_read(dir, strm, &dent));
	ut_asserteq_str("sub", dent.name);
	ut_asserteq(FS_DT_DIR, dent.type);
	ut_assertok(dir_read(dir, strm, &dent));
	ut_asserteq_str("file", dent.name);
	ut_asserteq(FS_DT_REG, dent.type);
	ut_asserteq(7, dent.size);
	ut_asserteq(-ENOENT, dir_read(dir, strm, &dent));
	ut_assertok(dir_close(dir, strm));

	/* Files and directories in a directory */
	ut_assertok(fs_lookup_dir(dev, "sub", &dir));
	ut_assertok(write_file(uts, dir, "inner", "data"));
	ut_asserteq(-ENOENT, dir_open_file(dir, "missing", DIR_O_RDONLY,
					   &fil));
	ut_asserteq(-EISDIR, dir_open_file(dir, "deeper", DIR_O_RDONLY, &fil));
	ut_asserteq(-ENOTDIR, fs_lookup_dir(dev, "sub/inner", &dir));
	ut_asserteq(-ENOENT, fs_lookup_dir(dev, "nodir", &dir));

	ut_asserteq(-ENOTEMPTY, fs_do_rmdir(dev, "sub"));
	ut_asserteq(-ENOTDIR, fs_do_rmdir(dev, "sub/inner"));
	ut_asserteq(-EISDIR, fs_do_unlink(dev, "sub/deeper"));
	ut_assertok(fs_do_unlink(dev, "sub/inner"));
	ut_asserteq(-ENOENT, fs_do_unlink(dev, "sub/inner"));
	ut_assertok(fs_do_rmdir(dev, "sub/deeper"));
	ut_assertok(fs_do_rmdir(dev, "sub"));
	ut_asserteq(-EBUSY, fs_do_rmdir(dev, ""));

	/* An open file cannot be removed */
	ut_assertok(fs_lookup_dir(dev, "", &dir));
	ut_assertok(dir_open_file(dir, "file", DIR_O_RDONLY, &fil));
	ut_asserteq(-EBUSY, fs_do_unlink(dev, "file"));
	ut_assertok(file_close(fil));
	ut_assertok(fs_do_unlink(dev, "file"));
	ut_asserteq(0, rfs->used);

	ut_assertok(fs_unmount(dev));
	ut_asserteq(-ENOTCONN, fs_unmount(dev));

	return 0;
}
DM_TEST(dm_test_ramfs_base, 0);

/* Test renaming in a ramfs */
static int dm_test_ramfs_rename(struct unit_test_state *uts)
{
	struct udevice *dev, *dir;

	ut_assertok(new_ramfs(uts, &dev));
	ut_assertok(fs_lookup_dir(dev, "", &dir));
	ut_assertok(write_file(uts, dir, "a", "first"));
	ut_assertok(write_file(uts, dir, "b", "second"));
	ut_assertok(fs_do_mkdir(dev, "d"));
	ut_assertok(fs_do_mkdir(dev, "d/e"));
	ut_assertok(fs_do_mkdir(dev, "empty"));

	/* A file replaces another */
	ut_assertok(fs_do_rename(dev, "a", "b"));
	ut_assertok(check_file(uts, dir, "b", "first"));
	ut_asserteq(-ENOENT, fs_do_unlink(dev, "a"));

	/* A file moves into a directory */
	ut_assertok(fs_do_rename(dev, "b", "d/c"));
	ut_assertok(fs_lookup_dir(dev, "d", &dir));
	ut_assertok(check_file(uts, dir, "c", "first"));

	/* A directory moves, with what is in it */
	ut_assertok(fs_do_rename(dev, "d", "f"));
	ut_assertok(fs_lookup_dir(dev, "f/e", &dir));
	ut_asserteq(-ENOENT, fs_lookup_dir(dev, "d", &dir));

	/* Types must match, and a directory must be empty to be replaced */
	ut_asserteq(-EISDIR, fs_do_rename(dev, "f/c", "empty"));
	ut_asserteq(-ENOTDIR, fs_do_rename(dev, "empty", "f/c"));
	ut_asserteq(-ENOTEMPTY, fs_do_rename(dev, "empty", "f"));
	ut_assertok(fs_do_rename(dev, "f/e", "empty"));

	/* A directory cannot move within itself */
	ut_asserteq(-EINVAL, fs_do_rename(dev, "f", "f/g"));
	ut_asserteq(-EINVAL, fs_do_rename(dev, "f", "empty/../f/g"));
	ut_asserteq(-EBUSY, fs_do_rename(dev, "", "x"));

	return 0;
}
DM_TEST(dm_test_ramfs_rename, 0);

/* Test symbolic links in a ramfs */
static int dm_test_ramfs_ln(struct unit_test_state *uts)
{
	struct udevice *dev, *dir, *fil;
	char buf[20];

	ut_assertok(new_ramfs(uts, &dev));
	ut_assertok(fs_do_mkdir(dev, "d"));
	ut_assertok(fs_lookup_dir(dev, "d", &dir));
	ut_assertok(write_file(uts, dir, "file", "contents"));

	ut_assertok(fs_do_ln(dev, "rel", "d/file"));
	ut_assertok(fs_do_ln(dev, "d/abs", "/d/file"));
	ut_assertok(fs_do_ln(dev, "dirlink", "d"));
	ut_asserteq(-EEXIST, fs_do_ln(dev, "rel", "elsewhere"));

	ut_asserteq(6, fs_readlink(dev, "rel", buf, sizeof(buf)));
	ut_asserteq_str("d/file", buf);
	ut_asserteq(3, fs_readlink(dev, "rel", buf, 4));
	ut_asserteq_str("d/f", buf);
	ut_asserteq(-EINVAL, fs_readlink(dev, "d", buf, sizeof(buf)));

	/* Links are followed for files and for directories */
	ut_assertok(fs_lookup_dir(dev, "", &dir));
	ut_assertok(check_file(uts, dir, "rel", "contents"));
	ut_assertok(fs_lookup_dir(dev, "dirlink", &dir));
	ut_assertok(check_file(uts, dir, "abs", "contents"));

	/* A link which leads nowhere, and one which leads to itself */
	ut_assertok(fs_do_ln(dev, "dangling", "nowhere"));
	ut_assertok(fs_do_ln(dev, "loop", "loop"));
	ut_assertok(fs_lookup_dir(dev, "", &dir));
	ut_asserteq(-ENOENT, dir_open_file(dir, "dangling", DIR_O_RDONLY,
					   &fil));
	ut_asserteq(-ELOOP, fs_lookup_dir(dev, "loop", &dir));

	/* Removing a link leaves its target alone */
	ut_assertok(fs_do_unlink(dev, "rel"));
	ut_assertok(fs_lookup_dir(dev, "d", &dir));
	ut_assertok(check_file(uts, dir, "file", "contents"));

	return 0;
}
DM_TEST(dm_test_ramfs_ln, 0);
