// SPDX-License-Identifier: GPL-2.0+
/*
 * Tests for the filesystems layer
 *
 * Copyright 2025 Simon Glass <sjg@chromium.org>
 */

#include <console.h>
#include <env.h>
#include <dir.h>
#include <dm.h>
#include <file.h>
#include <fs.h>
#include <fs_legacy.h>
#include <mapmem.h>
#include <os.h>
#include <sandbox_host.h>
#include <vfs.h>
#include <dm/device-internal.h>
#include <dm/test.h>
#include <dm/uclass-internal.h>
#include <test/ut.h>

#define READ_SIZE	0x20

/* Line shown by the mount command for devfs, which vfs_init() mounts */
#define DEV_MOUNT	"/dev                 devfs"

/* Header which the df command prints above its listing */
#define DF_HEADER	\
	"Filesystem        Blksz      Total       Used       Free  Size"

/* length of each line of the file the cat tests build, with its newline */
#define CAT_LINE_LEN	64

/* lines needed to take that file past the 0x1000 bytes cat reads at a time */
#define CAT_LINES	65

/* Test basic filesystem access */
static int dm_test_fs_base(struct unit_test_state *uts)
{
	struct udevice *dev;

	ut_assertok(uclass_first_device_err(UCLASS_FS, &dev));

	ut_assertok(fs_mount(dev));
	ut_asserteq(-EISCONN, fs_mount(dev));

	ut_assertok(fs_unmount(dev));
	ut_asserteq(-ENOTCONN, fs_unmount(dev));

	return 0;
}
DM_TEST(dm_test_fs_base, UTF_SCAN_FDT);

/* Test accessing a directory */
static int dm_test_fs_dir(struct unit_test_state *uts)
{
	struct udevice *fsdev, *dir;
	struct fs_dir_stream *strm;
	struct fs_dirent dent;
	int found;

	ut_assertok(uclass_first_device_err(UCLASS_FS, &fsdev));

	ut_assertok(fs_mount(fsdev));

	ut_asserteq(-ENOENT, fs_lookup_dir(fsdev, "does-not-exit", &dir));
	ut_assertok(fs_lookup_dir(fsdev, "", &dir));
	ut_assertnonnull(dir);
	ut_asserteq_str("hostfs.dir", dir->name);

	ut_assertok(dir_open(dir, &strm));
	found = 0;
	do {
		ut_assertok(dir_read(dir, strm, &dent));
		if (!strcmp("README", dent.name)) {
			ut_asserteq(FS_DT_REG, dent.type);
			found += 1;
		} else if (!strcmp("common", dent.name)) {
			ut_asserteq(FS_DT_DIR, dent.type);
			found += 1;
		}
	} while (found < 2);
	ut_assertok(dir_close(dir, strm));

	ut_assertok(fs_unmount(fsdev));

	return 0;
}
DM_TEST(dm_test_fs_dir, UTF_SCAN_FDT);

/* Test reading a file */
static int dm_test_fs_file(struct unit_test_state *uts)
{
	struct udevice *fsdev, *dir, *fil;
	struct file_uc_priv *uc_priv;
	char buf[READ_SIZE + 1];

	ut_assertok(uclass_first_device_err(UCLASS_FS, &fsdev));

	ut_assertok(fs_mount(fsdev));

	ut_assertok(fs_lookup_dir(fsdev, "", &dir));
	ut_assertnonnull(dir);
	ut_asserteq_str("hostfs.dir", dir->name);

	/* check the start and end of the README, which perhaps won't change */
	ut_assertok(dir_open_file(dir, "README", DIR_O_RDONLY, &fil));
	ut_assertnonnull(fil);
	ut_asserteq_str("hostfs.dir.file.1", fil->name);
	uc_priv = dev_get_uclass_priv(fil);
	ut_asserteq_str("README", uc_priv->leaf);
	ut_asserteq(0, uc_priv->pos);
	ut_assert(uc_priv->size > 0x400);

	buf[READ_SIZE] = '\0';
	ut_asserteq(READ_SIZE, file_read(fil, buf, READ_SIZE));
	ut_asserteq_str("# SPDX-License-Ident" "ifier: GPL-2", buf);
	ut_asserteq(0x20, uc_priv->pos);

	ut_asserteq(READ_SIZE, file_read_at(fil, buf, uc_priv->size - 0x20, 0));
	ut_asserteq_str("d the patch submission process.\n", buf);
	ut_asserteq(uc_priv->size, uc_priv->pos);

	return 0;
}
DM_TEST(dm_test_fs_file, UTF_SCAN_FDT);

/* Test writing a file */
static int dm_test_fs_file_write(struct unit_test_state *uts)
{
	struct udevice *fsdev, *dir, *fil;
	static const char data[] = "hello world\n";
	char buf[32];

	ut_assertok(uclass_first_device_err(UCLASS_FS, &fsdev));
	ut_assertok(fs_mount(fsdev));
	ut_assertok(fs_lookup_dir(fsdev, "", &dir));

	/* Write a new file */
	ut_assertok(dir_open_file(dir, "_test_write.tmp", DIR_O_WRONLY, &fil));
	ut_asserteq(sizeof(data) - 1,
		    file_write_at(fil, data, 0, sizeof(data) - 1));

	/* Read it back */
	ut_assertok(dir_open_file(dir, "_test_write.tmp", DIR_O_RDONLY, &fil));
	memset(buf, '\0', sizeof(buf));
	ut_asserteq(sizeof(data) - 1, file_read(fil, buf, sizeof(buf)));
	ut_asserteq_str("hello world\n", buf);

	/* Clean up */
	os_unlink("_test_write.tmp");

	return 0;
}
DM_TEST(dm_test_fs_file_write, UTF_SCAN_FDT);

/* Check whether a filesystem has a directory device for a path */
static bool fs_has_dir(struct udevice *fsdev, const char *path)
{
	struct udevice *dir;

	device_foreach_child(dir, fsdev) {
		struct dir_uc_priv *uc_priv;

		if (device_get_uclass_id(dir) != UCLASS_DIR)
			continue;
		uc_priv = dev_get_uclass_priv(dir);
		if (uc_priv->path && !strcmp(path, uc_priv->path))
			return true;
	}

	return false;
}

/* Test that removing or renaming a directory drops its directory device */
static int dm_test_fs_forget_dirs(struct unit_test_state *uts)
{
	struct udevice *fsdev, *dir;

	os_rmdir(".fs_forget1/sub");
	os_rmdir(".fs_forget1");
	os_rmdir(".fs_forget2/sub");
	os_rmdir(".fs_forget2");

	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));
	ut_assertok(fs_mount(fsdev));

	ut_assertok(fs_do_mkdir(fsdev, ".fs_forget1"));
	ut_assertok(fs_do_mkdir(fsdev, ".fs_forget1/sub"));
	ut_assertok(fs_lookup_dir(fsdev, ".fs_forget1", &dir));
	ut_assertok(fs_lookup_dir(fsdev, ".fs_forget1/sub", &dir));

	/* Renaming drops the directory and the one within it */
	ut_assertok(fs_do_rename(fsdev, ".fs_forget1", ".fs_forget2"));
	ut_assert(!fs_has_dir(fsdev, ".fs_forget1"));
	ut_assert(!fs_has_dir(fsdev, ".fs_forget1/sub"));

	ut_assertok(fs_lookup_dir(fsdev, ".fs_forget2/sub", &dir));
	ut_assertok(fs_do_rmdir(fsdev, ".fs_forget2/sub"));
	ut_assert(!fs_has_dir(fsdev, ".fs_forget2/sub"));

	/* A directory with something mounted on it stays where it is */
	if (IS_ENABLED(CONFIG_VFS)) {
		struct udevice *vfs;

		ut_assertok(vfs_init());
		vfs = vfs_root();
		ut_assertok(fs_lookup_dir(fsdev, ".fs_forget2", &dir));
		ut_assertok(vfs_mount(vfs, dir, fsdev));
		ut_asserteq(-EBUSY, fs_do_rename(fsdev, ".fs_forget2",
						 ".fs_forget1"));
		ut_asserteq(-EBUSY, fs_do_rmdir(fsdev, ".fs_forget2"));
		ut_assert(fs_has_dir(fsdev, ".fs_forget2"));

		ut_assertok(vfs_umount_all());
		ut_assertok(fs_mount(fsdev));
	}
	ut_assertok(fs_do_rmdir(fsdev, ".fs_forget2"));

	return 0;
}
DM_TEST(dm_test_fs_forget_dirs, UTF_SCAN_FDT);

/* Test the cat command where there is no VFS, so it takes a device */
static int dm_test_fs_cat_legacy(struct unit_test_state *uts)
{
	const char *text = "hello world\n";
	int len = strlen(text);
	int fd;

	/* with the VFS the command takes a path; the vfs_cat tests cover it */
	if (IS_ENABLED(CONFIG_VFS) || !IS_ENABLED(CONFIG_CMD_CAT) ||
	    !IS_ENABLED(CONFIG_SANDBOX))
		return -EAGAIN;

	/* nothing tidies up after a test which stops part-way */
	os_unlink(".cat_legacy");
	fd = os_open(".cat_legacy", OS_O_WRONLY | OS_O_CREAT | OS_O_TRUNC);
	ut_assert(fd >= 0);
	ut_asserteq(len, os_write(fd, text, len));
	os_close(fd);

	/* sandboxfs reads a file of the host, so no image is needed */
	ut_assertok(run_command("cat sandbox - .cat_legacy", 0));
	ut_assert_nextline("hello world");
	ut_assert_console_end();

	os_unlink(".cat_legacy");

	/* the command needs all three of its arguments */
	ut_asserteq(1, run_command("cat sandbox -", 0));
	ut_assert_nextline("cat - Print file to standard output");
	ut_assert_nextline_empty();
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("cat <interface> <dev[:part]> <file>");
		ut_assert_nextline(
			"  - Print file from 'dev' on 'interface' to standard output");
		ut_assert_nextline_empty();
	}
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_fs_cat_legacy, UTF_SCAN_FDT);

#if IS_ENABLED(CONFIG_VFS)
/* Helper: resolve and compare */
static int check_resolve(struct unit_test_state *uts, const char *cwd,
			 const char *path, const char *expected)
{
	char buf[256];
	const char *ret;

	ret = vfs_path_resolve(cwd, path, buf, sizeof(buf));
	ut_assertnonnull(ret);
	ut_asserteq_str(expected, ret);

	return 0;
}

/* Test vfs_path_resolve() - no VFS device needed */
static int dm_test_vfs_path_resolve(struct unit_test_state *uts)
{
	char buf[512], buf2[512];
	int i;

	/* NULL/empty path returns cwd */
	ut_assertok(check_resolve(uts, "/", NULL, "/"));
	ut_assertok(check_resolve(uts, "/", "", "/"));
	ut_assertok(check_resolve(uts, "/host", NULL, "/host"));

	/* Absolute path ignores cwd */
	ut_assertok(check_resolve(uts, "/host", "/mnt", "/mnt"));
	ut_assertok(check_resolve(uts, "/host", "/a/b", "/a/b"));

	/* Relative path is joined with cwd */
	ut_assertok(check_resolve(uts, "/", "foo", "/foo"));
	ut_assertok(check_resolve(uts, "/host", "file.txt", "/host/file.txt"));
	ut_assertok(check_resolve(uts, "/host", "sub/file", "/host/sub/file"));

	/* . is resolved */
	ut_assertok(check_resolve(uts, "/host", ".", "/host"));
	ut_assertok(check_resolve(uts, "/host", "./a", "/host/a"));

	/* .. is resolved */
	ut_assertok(check_resolve(uts, "/host", "..", "/"));
	ut_assertok(check_resolve(uts, "/host/sub", "..", "/host"));
	ut_assertok(check_resolve(uts, "/host/a", "../b", "/host/b"));

	/* .. at root stays at root */
	ut_assertok(check_resolve(uts, "/", "..", "/"));
	ut_assertok(check_resolve(uts, "/", "../..", "/"));

	/* Absolute path with . and .. */
	ut_assertok(check_resolve(uts, "/", "/host/./sub/..", "/host"));
	ut_assertok(check_resolve(uts, "/", "/a/b/../c", "/a/c"));

	/* Trailing slash */
	ut_assertok(check_resolve(uts, "/", "/host/", "/host"));

	/*
	 * Components which move back by less than their own length, after an
	 * empty or '.' component
	 */
	ut_assertok(check_resolve(uts, "/", "/host//sub", "/host/sub"));
	ut_assertok(check_resolve(uts, "/", "/a/./bcdef", "/a/bcdef"));
	ut_assertok(check_resolve(uts, "/host", "./sub/./file",
				  "/host/sub/file"));

	/* Stack overflow returns NULL (path with >64 components) */
	strcpy(buf, "/");
	for (i = 0; i < 65; i++) {
		if (i)
			strcat(buf, "/");
		strcat(buf, "a");
	}
	ut_assertnull(vfs_path_resolve("/", buf, buf2, sizeof(buf2)));

	return 0;
}
DM_TEST(dm_test_vfs_path_resolve, 0);

/* Test vfs_complete() tab completion */
static int dm_test_vfs_complete(struct unit_test_state *uts)
{
	struct udevice *vfs, *fsdev, *dir;
	char buf[2048];
	char *cmdv[16];

	ut_assertok(vfs_init());
	vfs = vfs_root();
	ut_assertnonnull(vfs);

	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));
	ut_assertok(vfs_resolve(vfs, "/host", &dir));
	ut_assertok(vfs_mount(vfs, dir, fsdev));

	/* Complete from root - should find /dev and the "host" mount point */
	ut_asserteq(2, vfs_complete(buf, "/", 16, cmdv));
	ut_asserteq_str("/dev/", cmdv[0]);
	ut_asserteq_str("/host/", cmdv[1]);

	/* Partial mount name */
	ut_assert(vfs_complete(buf, "/h", 16, cmdv) >= 1);
	ut_asserteq_str("/host/", cmdv[0]);

	/* Non-matching prefix should return 0 */
	ut_asserteq(0, vfs_complete(buf, "/z", 16, cmdv));

	/* Create a known file to complete against */
	memcpy(map_sysmem(0x10000, 5), "hello", 5);
	ut_assertok(run_command("save 10000 /host/.comp_test 5", 0));
	console_record_reset_enable();

	/* Complete inside mount */
	ut_assert(vfs_complete(buf, "/host/.comp_", 16, cmdv) >= 1);
	ut_asserteq_str(".comp_test", cmdv[0]);

	/* Complete with empty prefix shows entries */
	ut_assert(vfs_complete(buf, "/host/", 16, cmdv) >= 1);

	os_unlink(".comp_test");
	ut_assertok(vfs_umount_path(vfs, "/host"));

	return 0;
}
DM_TEST(dm_test_vfs_complete, UTF_SCAN_FDT);

/* Test VFS init and root directory operations */
static int dm_test_vfs_init(struct unit_test_state *uts)
{
	struct udevice *vfs, *dir;
	struct fs_dir_stream *strm;
	struct fs_dirent dent;

	ut_assertok(vfs_init());

	vfs = vfs_root();
	ut_assertnonnull(vfs);

	/* Look up the root directory */
	ut_assertok(fs_lookup_dir(vfs, "", &dir));
	ut_assertnonnull(dir);

	/* the root holds only the directory which devfs is mounted on */
	ut_assertok(dir_open(dir, &strm));
	ut_assertok(dir_read(dir, strm, &dent));
	ut_asserteq_str("dev", dent.name);
	ut_asserteq(-ENOENT, dir_read(dir, strm, &dent));
	ut_assertok(dir_close(dir, strm));

	/* vfs_resolve("/") should return the root dir */
	ut_assertok(vfs_resolve(vfs, "/", &dir));
	ut_assertnonnull(dir);

	/* vfs_resolve with bad paths should fail */
	ut_asserteq(-EINVAL, vfs_resolve(vfs, NULL, &dir));
	ut_asserteq(-EINVAL, vfs_resolve(vfs, "no_slash", &dir));

	/* rootfs cannot be unmounted */
	ut_asserteq(-EBUSY, fs_unmount(vfs));

	return 0;
}
DM_TEST(dm_test_vfs_init, UTF_SCAN_FDT);

/* Test that the root directory lists mount points */
static int dm_test_vfs_dir(struct unit_test_state *uts)
{
	struct udevice *vfs, *fsdev, *dir, *root_dir;
	struct fs_dir_stream *strm;
	struct fs_dirent dent;

	ut_assertok(vfs_init());
	vfs = vfs_root();
	ut_assertnonnull(vfs);

	/* Root dir should hold only /dev before any other mounts */
	ut_assertok(fs_lookup_dir(vfs, "", &root_dir));
	ut_assertok(dir_open(root_dir, &strm));
	ut_assertok(dir_read(root_dir, strm, &dent));
	ut_asserteq_str("dev", dent.name);
	ut_asserteq(-ENOENT, dir_read(root_dir, strm, &dent));
	ut_assertok(dir_close(root_dir, strm));

	/* Mount the sandbox FS at /host */
	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));
	ut_assertok(vfs_resolve(vfs, "/host", &dir));
	ut_assertok(vfs_mount(vfs, dir, fsdev));

	/* Root dir should now list "host" too */
	ut_assertok(fs_lookup_dir(vfs, "", &root_dir));
	ut_assertok(dir_open(root_dir, &strm));
	ut_assertok(dir_read(root_dir, strm, &dent));
	ut_asserteq_str("dev", dent.name);
	ut_assertok(dir_read(root_dir, strm, &dent));
	ut_asserteq_str("host", dent.name);
	ut_asserteq(FS_DT_DIR, dent.type);
	ut_asserteq(-ENOENT, dir_read(root_dir, strm, &dent));
	ut_assertok(dir_close(root_dir, strm));

	ut_assertok(vfs_umount_path(vfs, "/host"));

	return 0;
}
DM_TEST(dm_test_vfs_dir, UTF_SCAN_FDT);

/* Test basic VFS mount, find_mount, ls and umount */
static int dm_test_vfs_mount(struct unit_test_state *uts)
{
	struct udevice *vfs, *fsdev, *dir, *mnt;
	const char *subpath;

	ut_assertok(vfs_init());
	vfs = vfs_root();
	ut_assertnonnull(vfs);

	/* Find the sandbox FS (not the vfs_rootfs) */
	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));

	/* Resolve /host to a mount-point DIR */
	ut_assertok(vfs_resolve(vfs, "/host", &dir));

	/* Mount the sandbox FS at /host */
	ut_assertok(vfs_mount(vfs, dir, fsdev));

	/* Mounting same FS at another path is OK (-EISCONN ignored) */
	ut_assertok(vfs_resolve(vfs, "/other", &dir));
	ut_assertok(vfs_mount(vfs, dir, fsdev));
	ut_assertok(vfs_umount_path(vfs, "/other"));

	/* vfs_print_mounts() should show the /host mount after /dev */
	console_record_reset_enable();
	vfs_print_mounts();
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("/host");
	ut_assert_console_end();

	/* find_mount should resolve /host exactly */
	ut_assertok(vfs_find_mount(vfs, "/host", &mnt, &subpath));
	ut_asserteq_str("", subpath);

	/* find_mount should strip mount prefix from subpath */
	ut_assertok(vfs_find_mount(vfs, "/host/some/path", &mnt, &subpath));
	ut_asserteq_str("some/path", subpath);
	ut_asserteq_ptr(fsdev, vfs_mount_target(mnt));

	/* find_mount should handle trailing component */
	ut_assertok(vfs_find_mount(vfs, "/host/file.txt", &mnt, &subpath));
	ut_asserteq_str("file.txt", subpath);

	/* an unmounted path is in the VFS root */
	ut_assertok(vfs_find_mount(vfs, "/nowhere", &mnt, &subpath));
	ut_assertnull(mnt);
	ut_asserteq_str("nowhere", subpath);
	ut_asserteq_ptr(vfs, vfs_mount_target(mnt));

	/* find_mount with partial prefix should not match */
	ut_assertok(vfs_find_mount(vfs, "/hostal", &mnt, &subpath));
	ut_assertnull(mnt);
	ut_asserteq_str("hostal", subpath);

	/* vfs_resolve with intermediate non-mount should fail */
	ut_asserteq(-ENOENT, vfs_resolve(vfs, "/bogus/sub", &dir));

	/* Unmount */
	ut_assertok(vfs_umount_path(vfs, "/host"));

	/* Should not be mounted any more */
	ut_assertok(vfs_find_mount(vfs, "/host", &mnt, &subpath));
	ut_assertnull(mnt);

	/* Double umount should fail */
	ut_asserteq(-ENOENT, vfs_umount_path(vfs, "/host"));

	/* Umount of never-mounted path should fail */
	ut_asserteq(-ENOENT, vfs_umount_path(vfs, "/bogus"));

	return 0;
}
DM_TEST(dm_test_vfs_mount, UTF_SCAN_FDT);

/* Test that looking up a missing path in the VFS root adds nothing to it */
static int dm_test_vfs_root_lookup(struct unit_test_state *uts)
{
	struct udevice *vfs, *fsdev, *dir;
	struct fs_statfs stats;
	struct fs_dirent dent;
	struct vfs_dir vdir;
	char buf[20];

	ut_assertok(vfs_init());
	vfs = vfs_root();
	ut_assertnonnull(vfs);

	ut_asserteq(-ENOENT, vfs_stat("/nothere", &dent));
	ut_asserteq(-ENOENT, vfs_rmdir("/nothere"));
	ut_asserteq(-ENOENT, vfs_mkdir("/nothere/tmp"));
	ut_asserteq(-ENOENT, vfs_chdir("/nothere"));

	/* the root reports its usage, with nothing in it yet */
	ut_assertok(vfs_statfs("/", &stats));
	ut_asserteq(1024, stats.bsize);
	ut_asserteq(stats.blocks, stats.bfree);
	ut_assert(stats.bfree > 0);

	/* and it is not a link */
	ut_asserteq(-EINVAL, vfs_readlink("/", buf, sizeof(buf)));

	/* The root must still hold only /dev */
	ut_assertok(vfs_opendir("/", &vdir));
	ut_assertok(vfs_readdir(&vdir, &dent));
	ut_asserteq_str("dev", dent.name);
	ut_asserteq(-ENOENT, vfs_readdir(&vdir, &dent));
	ut_assertok(vfs_closedir(&vdir));

	/* Mounting creates the mount point, which is then the only new entry */
	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));
	ut_assertok(vfs_resolve(vfs, "/host", &dir));
	ut_assertok(vfs_mount(vfs, dir, fsdev));

	ut_assertok(vfs_opendir("/", &vdir));
	ut_assertok(vfs_readdir(&vdir, &dent));
	ut_asserteq_str("dev", dent.name);
	ut_assertok(vfs_readdir(&vdir, &dent));
	ut_asserteq_str("host", dent.name);
	ut_asserteq(FS_DT_DIR, dent.type);
	ut_asserteq(-ENOENT, vfs_readdir(&vdir, &dent));
	ut_assertok(vfs_closedir(&vdir));

	ut_assertok(vfs_umount_path(vfs, "/host"));

	return 0;
}
DM_TEST(dm_test_vfs_root_lookup, UTF_SCAN_FDT);

/* Test files and directories in the VFS root */
static int dm_test_vfs_root_files(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mkdir /tmp /tmp/sub", 0));
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /tmp/sub/file 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assertok(run_command("save 1000 /top 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assert_console_end();

	ut_assertok(run_command("ls /", 0));
	ut_assert_nextline("dev/    tmp/    top");
	ut_assert_console_end();

	ut_assertok(run_command("cat /tmp/sub/file", 0));
	ut_assert_nextline("hello");
	ut_assert_console_end();

	/* a link to a file in the root */
	ut_assertok(run_command("ln tmp/sub/file /link", 0));
	ut_assertok(run_command("cat /link", 0));
	ut_assert_nextline("hello");
	ut_assert_console_end();

	ut_assertok(run_command("mv /top /tmp/top", 0));
	ut_assertok(run_command("cd /tmp; pwd", 0));
	ut_assert_nextline("/tmp");
	ut_assertok(run_command("ls", 0));
	ut_assert_nextline("sub/    top");
	ut_assert_console_end();
	ut_assertok(run_command("cd /", 0));

	/* a filesystem mounted on a directory hides what is in it */
	ut_assertok(run_command("mkdir /mnt", 0));
	ut_assertok(run_command("save 1000 /mnt/file 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assertok(run_command("mount hostfs /mnt", 0));
	ut_assertok(run_command("stat /mnt/Kbuild", 0));
	console_record_reset_enable();
	ut_asserteq(1, run_command("stat /mnt/file", 0));
	console_record_reset_enable();
	ut_asserteq(1, run_command("rm -r /mnt", 0));
	ut_assert_nextline(
		"Cannot remove '/mnt': -16: Device or resource busy");
	ut_assert_console_end();
	ut_assertok(run_command("umount /mnt", 0));

	/* the file is still there once unmounted */
	ut_assertok(run_command("cat /mnt/file", 0));
	ut_assert_nextline("hello");
	ut_assert_console_end();

	/* and on a directory within a directory */
	ut_assertok(run_command("mount hostfs /tmp//sub/", 0));
	ut_assertok(run_command("stat /tmp/sub/Kbuild", 0));
	console_record_reset_enable();
	ut_assertok(run_command("umount /tmp/sub", 0));

	ut_assertok(run_command("rm -r /tmp /mnt", 0));
	ut_assertok(run_command("rm /link", 0));
	ut_assertok(run_command("ls /", 0));
	ut_assert_nextline("dev/");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_root_files, UTF_SCAN_FDT);

/* Test writing part of a file with vfs_write_file() */
static int dm_test_vfs_write_file(struct unit_test_state *uts)
{
	struct fs_dirent dent;
	char buf[10];
	long actual;

	ut_assertok(vfs_init());
	ut_assertok(vfs_mkdir("/tmp"));

	/* this creates the file */
	ut_assertok(vfs_write_file("/tmp/file", "hello", 0, 5, &actual));
	ut_asserteq(5, actual);

	/* writing part-way through keeps the rest */
	ut_assertok(vfs_write_file("/tmp/file", "XY", 1, 2, &actual));
	ut_asserteq(2, actual);
	ut_assertok(vfs_read_file("/tmp/file", buf, 0, 5, &actual));
	ut_asserteq(5, actual);
	ut_asserteq_mem("hXYlo", buf, 5);

	/* writing nothing creates an empty file */
	ut_assertok(vfs_write_file("/tmp/empty", buf, 0, 0, &actual));
	ut_asserteq(0, actual);
	ut_assertok(vfs_stat("/tmp/empty", &dent));
	ut_asserteq(0, dent.size);

	ut_assertok(vfs_unlink_recursive("/tmp"));

	return 0;
}
DM_TEST(dm_test_vfs_write_file, UTF_SCAN_FDT);

/* Test the ls command */
static int dm_test_vfs_ls(struct unit_test_state *uts)
{
	char expect[100];
	int i;

	ut_assertok(vfs_init());

	/* each column fits the longest name, with as many as fit across */
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	for (i = 0; i < 10; i++)
		ut_assertok(run_commandf("save 1000 /file%d 5", i));
	ut_assertok(run_command("mkdir /dir", 0));
	ut_assertok(run_command("ln file1 /link", 0));
	console_record_reset_enable();

	ut_assertok(run_command("ls /", 0));
	*expect = '\0';
	strcat(expect, "dev/     dir/     ");
	for (i = 0; i < 6; i++)
		sprintf(expect + strlen(expect), "file%d    ", i);
	expect[strlen(expect) - 4] = '\0';
	ut_assert_nextline("%s", expect);
	ut_assert_nextline("file6    file7    file8    file9    link@");
	ut_assert_console_end();

	/* a long listing shows the type, size and target of a link */
	ut_assertok(run_command("ls -l /", 0));
	ut_assert_nextline("d          0 dev");
	ut_assert_nextline("d          0 dir");
	for (i = 0; i < 10; i++)
		ut_assert_nextline("-          5 file%d", i);
	ut_assert_nextline("l          5 link -> file1");
	ut_assert_console_end();

	/* a file, or a link, is shown by itself */
	ut_assertok(run_command("ls /file3", 0));
	ut_assert_nextline("/file3");
	ut_assertok(run_command("ls /link", 0));
	ut_assert_nextline("/link@");
	ut_assertok(run_command("ls -l /link", 0));
	ut_assert_nextline("l          5 /link -> file1");
	ut_assert_console_end();

	/* an empty directory shows nothing */
	ut_assertok(run_command("ls /dir", 0));
	ut_assert_console_end();

	/* -R lists each directory within, each with its path */
	ut_assertok(run_command("mkdir /dir/sub", 0));
	ut_assertok(run_command("save 1000 /dir/sub/inner 5", 0));
	console_record_reset_enable();
	ut_assertok(run_command("ls -R /dir", 0));
	ut_assert_nextline("/dir:");
	ut_assert_nextline("sub/");
	ut_assert_nextline("/dir/sub:");
	ut_assert_nextline("inner");
	ut_assert_console_end();

	/* several paths are listed in turn, carrying on after a failure */
	ut_asserteq(1, run_command("ls /dir /nowhere /file2 /dir/sub", 0));
	ut_assert_nextline("/dir:");
	ut_assert_nextline("sub/");
	ut_assert_nextline(
		"Cannot list '/nowhere': -2: No such file or directory");
	ut_assert_nextline("/file2");
	ut_assert_nextline("/dir/sub:");
	ut_assert_nextline("inner");
	ut_assert_console_end();

	ut_asserteq(1, run_command("ls /nowhere", 0));
	ut_assert_nextline(
		"Cannot list '/nowhere': -2: No such file or directory");
	ut_assert_console_end();

	ut_asserteq(1, run_command("ls -x", 0));
	ut_assert_nextline("ls - list files in a directory (default cwd)");
	console_record_reset_enable();

	return 0;
}
DM_TEST(dm_test_vfs_ls, UTF_SCAN_FDT);

/* Test copying several files, and directories */
static int dm_test_vfs_cp_dirs(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mkdir -p /a/b /into", 0));
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /a/f 5", 0));
	ut_assertok(run_command("save 1000 /a/b/g 3", 0));
	console_record_reset_enable();

	/* files go into a directory, keeping their names */
	ut_assertok(run_command("fs cp /a/f /a/b/g /into", 0));
	ut_assert_nextline("8 bytes copied");
	ut_assertok(run_command("ls -l /into", 0));
	ut_assert_nextline("-          5 f");
	ut_assert_nextline("-          3 g");
	ut_assert_console_end();

	/* a directory needs -r, then comes with what is in it */
	ut_asserteq(1, run_command("fs cp /a /copy", 0));
	ut_assert_nextline("Cannot copy directory '/a' without -r");
	ut_assert_console_end();
	ut_assertok(run_command("fs cp -r /a /copy", 0));
	ut_assert_nextline("8 bytes copied");
	ut_assertok(run_command("ls -R /copy", 0));
	ut_assert_nextline("/copy:");
	ut_assert_nextline("b/    f");
	ut_assert_nextline("/copy/b:");
	ut_assert_nextline("g");
	ut_assert_console_end();

	/* several sources need a directory to go into */
	ut_asserteq(1, run_command("fs cp /a/f /a/b/g /a/f2", 0));
	ut_assert_nextline("Cannot copy into '/a/f2': -20: Not a directory");
	ut_assert_console_end();

	/* nothing is copied onto itself or into itself */
	ut_asserteq(1, run_command("fs cp /a/f /a/../a/f", 0));
	ut_assert_nextline("Cannot copy '/a/f' to '/a/../a/f'");
	ut_asserteq(1, run_command("fs cp -r /a /a/b", 0));
	ut_assert_nextline("Cannot copy '/a' to '/a/b/a'");
	ut_assert_console_end();
	ut_assertok(run_command("cat /a/f", 0));
	ut_assert_nextline("hello");
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cp_dirs, UTF_SCAN_FDT);

/* Test the cp command with paths, which copies files */
static int dm_test_vfs_cp_cmd(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mkdir /d", 0));
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /d/f 5", 0));
	console_record_reset_enable();

	ut_assertok(run_command("cp /d/f /d/copy", 0));
	ut_assert_nextline("5 bytes copied");
	ut_assertok(run_command("cp -r /d /e", 0));
	ut_assert_nextline("10 bytes copied");
	ut_assertok(run_command("ls /e", 0));
	ut_assert_nextline("copy    f");
	ut_assert_console_end();

	/* a name which is a hex number needs a directory to be a path */
	ut_assertok(run_command("cd /d", 0));
	ut_assertok(run_command("cp f ./cafe", 0));
	ut_assert_nextline("5 bytes copied");
	ut_assertok(run_command("cat /d/cafe", 0));
	ut_assert_nextline("hello");
	ut_assertok(run_command("cd /", 0));
	ut_assert_console_end();

	/* hex numbers still copy memory */
	memset(map_sysmem(0x2000, 5), '\0', 5);
	ut_assertok(run_command("cp.b 1000 2000 5", 0));
	ut_asserteq_mem("hello", map_sysmem(0x2000, 5), 5);
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cp_cmd, UTF_SCAN_FDT);

/* Test the cmp command with paths, which compares files */
static int dm_test_vfs_cmp_cmd(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	memset(map_sysmem(0x1000, 0x10), 'A', 0x10);
	ut_assertok(run_command("save 1000 /a 10", 0));
	ut_assertok(run_command("save 1000 /b 10", 0));
	ut_assertok(run_command("save 1000 /short 8", 0));
	*(char *)map_sysmem(0x1005, 1) = 'B';
	ut_assertok(run_command("save 1000 /diff 10", 0));
	console_record_reset_enable();

	/* nothing is printed when the files are the same */
	ut_assertok(run_command("cmp /a /b", 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("cmp /a /diff", 0));
	ut_assert_nextline("'/a' and '/diff' differ at offset 0x5");
	ut_asserteq(1, run_command("cmp /a /short", 0));
	ut_assert_nextline("'/a' and '/short' differ in size");
	ut_asserteq(1, run_command("cmp /a /nowhere", 0));
	ut_assert_nextline(
		"Cannot open '/nowhere': -2: No such file or directory");
	ut_assert_console_end();

	/* it takes exactly two paths */
	ut_asserteq(1, run_command("cmp /a", 0));
	ut_assert_nextline("cmp - compare memory or files");
	console_record_reset_enable();

	return 0;
}
DM_TEST(dm_test_vfs_cmp_cmd, UTF_SCAN_FDT);

/* Test the readlink command */
static int dm_test_vfs_readlink(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("ln ../some/where /link", 0));
	ut_assertok(run_command("mkdir /dir", 0));
	ut_assertok(run_command("readlink /link", 0));
	ut_assert_nextline("../some/where");
	ut_assert_console_end();

	ut_assertok(run_command("readlink /link target", 0));
	ut_assert_console_end();
	ut_asserteq_str("../some/where", env_get("target"));

	ut_asserteq(1, run_command("readlink /dir", 0));
	ut_assert_nextline("Cannot read link '/dir': -22: Invalid argument");
	ut_asserteq(1, run_command("readlink /nowhere", 0));
	ut_assert_nextline(
		"Cannot read link '/nowhere': -2: No such file or directory");
	ut_assert_console_end();

	ut_asserteq(1, run_command("readlink", 0));
	ut_assert_nextline("readlink - show the target of a symbolic link");
	console_record_reset_enable();

	return 0;
}
DM_TEST(dm_test_vfs_readlink, UTF_SCAN_FDT);

/* Test the basename and dirname commands */
static int dm_test_vfs_basename(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	static const struct {
		const char *path, *base, *dir;
	} cases[] = {
		{ "/a/b/c", "c", "/a/b" },
		{ "/a/b/", "b", "/a" },
		{ "/a//b", "b", "/a" },
		{ "/a", "a", "/" },
		{ "a/b", "b", "a" },
		{ "a", "a", "." },
		{ "/", "/", "/" },
	};
	int i;

	for (i = 0; i < ARRAY_SIZE(cases); i++) {
		ut_assertok(run_commandf("basename %s", cases[i].path));
		ut_assert_nextline("%s", cases[i].base);
		ut_assertok(run_commandf("dirname %s", cases[i].path));
		ut_assert_nextline("%s", cases[i].dir);
		ut_assert_console_end();
	}

	ut_assertok(run_command("basename /mnt/boot/ name", 0));
	ut_asserteq_str("boot", env_get("name"));
	ut_assertok(run_command("dirname /mnt/boot/ name", 0));
	ut_asserteq_str("/mnt", env_get("name"));
	ut_assert_console_end();

	ut_asserteq(1, run_command("basename", 0));
	ut_assert_nextline("basename - show the last component of a path");
	console_record_reset_enable();
	ut_asserteq(1, run_command("dirname", 0));
	ut_assert_nextline("dirname - show the directory part of a path");
	console_record_reset_enable();

	return 0;
}
DM_TEST(dm_test_vfs_basename, UTF_SCAN_FDT);

/* Test a mount on a directory below one which is not a mount point */
static int dm_test_vfs_mount_nested(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_asserteq(1, run_command("stat /host/test/py/Kbuild", 0));
	console_record_reset_enable();

	/* hostfs again, two directories down within itself */
	ut_assertok(run_command("mount hostfs /host/test/py", 0));
	ut_assertok(run_command("stat /host/test/py/Kbuild", 0));
	console_record_reset_enable();
	ut_asserteq(1, run_command("mount hostfs /host/test/py", 0));
	ut_assert_nextline("mount failed: -16: Device or resource busy");
	ut_assert_console_end();

	/* the outer filesystem cannot go first */
	ut_asserteq(1, run_command("umount /host", 0));
	ut_assert_nextline("umount failed: -16: Device or resource busy");
	ut_assert_console_end();

	/* hostfs stays mounted at /host after the inner one goes */
	ut_assertok(run_command("umount /host/test/py", 0));
	ut_asserteq(1, run_command("stat /host/test/py/Kbuild", 0));
	console_record_reset_enable();
	ut_assertok(run_command("stat /host/Kbuild", 0));
	console_record_reset_enable();
	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	/* umount -a takes them in the right order */
	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assertok(run_command("mount hostfs /host/test/py", 0));
	ut_assertok(run_command("umount -a", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_nested, UTF_SCAN_FDT);

/* Count the filesystem devices which use a driver */
static int count_fs_devs(const char *drv_name)
{
	struct udevice *dev;
	struct uclass *uc;
	int count = 0;

	if (uclass_get(UCLASS_FS, &uc))
		return -1;
	uclass_foreach_dev(dev, uc) {
		if (!strcmp(drv_name, dev->driver->name))
			count++;
	}

	return count;
}

/* Test the mount command with the filesystem type given */
static int dm_test_vfs_mount_type(struct unit_test_state *uts)
{
	struct udevice *dev, *blk;
	struct blk_desc *desc;
	char fname[256];

	ut_assertok(vfs_init());

	ut_assertok(os_persistent_file(fname, sizeof(fname), "2MB.ext2.img"));
	ut_assertok(host_create_device("mnttest", true, DEFAULT_BLKSZ, &dev));
	ut_assertok(host_attach_file(dev, fname));
	ut_assertok(blk_get_from_parent(dev, &blk));
	ut_assertok(device_probe(blk));
	desc = dev_get_uclass_plat(blk);

	/* with nothing else mounted the list holds only /dev */
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();

	ut_assertok(run_commandf("mount -t ext4 host %x:0 /mnt", desc->devnum));
	ut_assert_console_end();

	/* the list names the device which the mount created */
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("%-20s ext4_fs.", "/mnt");
	ut_assert_console_end();

	/* a type with no driver behind it */
	ut_asserteq(1, run_commandf("mount -t nosuch host %x:0 /other",
				    desc->devnum));
	ut_assert_nextline("mount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* the type is needed when the option is given */
	ut_asserteq(1, run_commandf("mount -t ext4 host %x:0", desc->devnum));
	ut_assert_nextline("mount failed: -22: Invalid argument");
	ut_assert_console_end();

	ut_asserteq(1, count_fs_devs("ext4_fs"));
	ut_assertok(run_command("umount /mnt", 0));
	ut_assert_console_end();

	/* the device which the mount created goes with it */
	ut_asserteq(0, count_fs_devs("ext4_fs"));
	ut_assertok(run_commandf("mount host %x:0 /mnt", desc->devnum));
	ut_asserteq(1, count_fs_devs("ext4_fs"));
	ut_assertok(run_command("umount /mnt", 0));
	ut_asserteq(0, count_fs_devs("ext4_fs"));
	ut_assert_console_end();

	ut_assertok(host_detach_file(dev));
	ut_assertok(device_unbind(dev));

	return 0;
}
DM_TEST(dm_test_vfs_mount_type, UTF_SCAN_FDT);

/* Test that a mount records the partition it is on */
static int dm_test_vfs_mount_part(struct unit_test_state *uts)
{
	struct udevice *mnt, *fsdev;
	const char *subpath;
	struct fs_plat *plat;

	ut_assertok(vfs_init());

	/* the first partition of mmc1 holds a FAT filesystem */
	ut_assertok(run_command("mount mmc 1:1 /mnt", 0));
	ut_assert_console_end();

	ut_assertok(vfs_find_mount(vfs_root(), "/mnt", &mnt, &subpath));
	ut_assertnonnull(mnt);
	fsdev = vfs_mount_target(mnt);
	plat = dev_get_uclass_plat(fsdev);
	ut_asserteq(1, plat->part_num);

	ut_assertok(run_command("umount /mnt", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_part, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test mounting a partition in its own directory */
static int dm_test_vfs_mount_blk(struct unit_test_state *uts)
{
	struct blk_desc *desc;
	struct udevice *mnt;
	char path[40], small[8];

	ut_assertok(vfs_init());
	desc = blk_get_devnum_by_uclass_id(UCLASS_MMC, 1);
	ut_assertnonnull(desc);
	ut_asserteq(-ENOENT, vfs_find_blk(desc, 1, &mnt));

	ut_asserteq(-ENOSPC, vfs_mount_blk(desc, 1, small, sizeof(small)));
	ut_asserteq(-ENOENT, vfs_find_blk(desc, 1, &mnt));

	ut_assertok(vfs_mount_blk(desc, 1, path, sizeof(path)));
	ut_asserteq_str("/mnt/mmc1.1", path);
	ut_assertok(vfs_find_blk(desc, 1, &mnt));
	ut_asserteq(1, count_fs_devs("fat_fs"));

	/* the partition is mounted only once */
	ut_assertok(vfs_mount_blk(desc, 1, path, sizeof(path)));
	ut_asserteq_str("/mnt/mmc1.1", path);
	ut_asserteq(1, count_fs_devs("fat_fs"));
	ut_assertok(run_command("umount /mnt/mmc1.1", 0));

	/* a mount which is elsewhere is used as it is */
	ut_assertok(run_command("mount mmc 1:1 /boot", 0));
	ut_assertok(vfs_mount_blk(desc, 1, path, sizeof(path)));
	ut_asserteq_str("/boot", path);
	ut_asserteq(1, count_fs_devs("fat_fs"));
	ut_asserteq(-ENOSPC, vfs_mount_blk(desc, 1, small, 4));
	ut_assertok(run_command("umount /boot", 0));

	/* a partition which does not exist */
	ut_asserteq(-ENOENT, vfs_mount_blk(desc, 9, path, sizeof(path)));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_blk, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test the mount command with a block device but no mount point */
static int dm_test_vfs_mount_dir(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount mmc 1:1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assert_console_end();

	/* mounting it again just shows where it is */
	ut_assertok(run_command("mount mmc 1:1", 0));
	ut_assert_nextline("/mnt/mmc1.1");
	ut_assert_console_end();
	ut_asserteq(1, count_fs_devs("fat_fs"));

	ut_assertok(run_command("ls /mnt/mmc1.1/extlinux", 0));
	ut_assert_nextline("extlinux.conf");
	ut_assert_console_end();

	ut_asserteq(1, run_command("mount mmc 1:7", 0));
	ut_assert_nextline("** Invalid partition 7 **");
	ut_assert_nextline("mount failed: -2: No such file or directory");
	ut_assert_console_end();

	ut_assertok(run_command("umount /mnt/mmc1.1", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_dir, UTF_SCAN_FDT | UTF_CONSOLE);

/**
 * attach_image() - Attach a test image to a new host device
 *
 * @uts: Test state
 * @label: Label for the host device
 * @leaf: Name of the image in the persistent-data directory
 * @devp: Returns the host device
 * @descp: Returns the block device's descriptor
 * Return: 0 if OK, 1 on failure
 */
static int attach_image(struct unit_test_state *uts, const char *label,
			const char *leaf, struct udevice **devp,
			struct blk_desc **descp)
{
	struct udevice *blk;
	char fname[256];

	ut_assertok(os_persistent_file(fname, sizeof(fname), leaf));
	ut_assertok(host_create_device(label, true, DEFAULT_BLKSZ, devp));
	ut_assertok(host_attach_file(*devp, fname));
	ut_assertok(blk_get_from_parent(*devp, &blk));
	ut_assertok(device_probe(blk));
	*descp = dev_get_uclass_plat(blk);

	return 0;
}

/* Test that two FAT filesystems can be mounted at once */
static int dm_test_vfs_mount_two_fat(struct unit_test_state *uts)
{
	struct blk_desc *desc;
	struct udevice *dev;

	ut_assertok(vfs_init());
	ut_assertok(attach_image(uts, "fat2", "1MB.fat32.img", &dev, &desc));

	ut_assertok(run_command("mount mmc 1:1 /a", 0));
	ut_assertok(run_commandf("mount host %x:0 /b", desc->devnum));
	ut_assertok(run_command("ls /b", 0));
	ut_assert_console_end();

	/* the first is still read from its own device */
	ut_assertok(run_command("ls /a/extlinux", 0));
	ut_assert_nextline("extlinux.conf");
	ut_assert_console_end();

	ut_assertok(run_command("umount /b", 0));
	ut_assertok(run_command("ls /a/extlinux", 0));
	ut_assert_nextline("extlinux.conf");
	ut_assert_console_end();

	ut_assertok(run_command("umount /a", 0));
	ut_assertok(host_detach_file(dev));
	ut_assertok(device_unbind(dev));

	return 0;
}
DM_TEST(dm_test_vfs_mount_two_fat, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test that two ext4 filesystems can be mounted at once */
static int dm_test_vfs_mount_two_ext4(struct unit_test_state *uts)
{
	struct blk_desc *desc1, *desc2;
	struct udevice *dev1, *dev2;
	struct fs_dirent dent;

	ut_assertok(vfs_init());
	ut_assertok(attach_image(uts, "ext1", "2MB.ext2.img", &dev1, &desc1));
	ut_assertok(attach_image(uts, "ext2", "flash.ext4.img", &dev2,
				 &desc2));

	ut_assertok(run_commandf("mount host %x:0 /a", desc1->devnum));
	ut_assertok(run_commandf("mount host %x:0 /b", desc2->devnum));
	ut_assert_console_end();

	/* only the second has a /bin, so the first is read from its device */
	ut_assertok(vfs_stat("/b/bin", &dent));
	ut_asserteq(-ENOENT, vfs_stat("/a/bin", &dent));
	ut_assertok(vfs_stat("/a/lost+found", &dent));

	ut_assertok(run_command("umount /b", 0));
	ut_asserteq(-ENOENT, vfs_stat("/a/bin", &dent));
	ut_assertok(vfs_stat("/a/lost+found", &dent));
	ut_assert_console_end();

	ut_assertok(run_command("umount /a", 0));
	ut_assertok(host_detach_file(dev2));
	ut_assertok(device_unbind(dev2));
	ut_assertok(host_detach_file(dev1));
	ut_assertok(device_unbind(dev1));

	return 0;
}
DM_TEST(dm_test_vfs_mount_two_ext4, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test mounting a new ramfs */
static int dm_test_vfs_mount_ramfs(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mkdir /mnt", 0));
	ut_assertok(run_command("mount -t ramfs /mnt/a", 0));
	ut_assertok(run_command("mount -t ramfs /mnt/b", 0));
	ut_assert_console_end();
	ut_asserteq(2, count_fs_devs("ramfs"));

	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("%-20s ramfs.", "/mnt/a");
	ut_assert_nextlinen("%-20s ramfs.", "/mnt/b");
	ut_assert_console_end();

	/* each one is a filesystem of its own */
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /mnt/a/file 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assertok(run_command("ls /mnt/a", 0));
	ut_assert_nextline("file");
	ut_assert_console_end();
	ut_assertok(run_command("ls /mnt/b", 0));
	ut_assert_console_end();
	ut_asserteq(1, run_command("mv /mnt/a/file /mnt/b/file", 0));
	ut_assert_nextline("Error: -18: Cross-device link");
	ut_assert_console_end();

	/* a name which is not a filesystem driver, or not a driver at all */
	ut_asserteq(1, run_command("mount -t sandbox_serial /mnt/c", 0));
	ut_assert_nextline("mount failed: -22: Invalid argument");
	ut_asserteq(1, run_command("mount -t nosuch /mnt/c", 0));
	ut_assert_nextline("mount failed: -2: No such file or directory");
	ut_asserteq(1, run_command("mount -t ramfs /mnt/a", 0));
	ut_assert_nextline("mount failed: -16: Device or resource busy");
	ut_assert_console_end();

	/* unmounting removes the ramfs, with what is in it */
	ut_assertok(run_command("umount /mnt/a", 0));
	ut_assertok(run_command("umount /mnt/b", 0));
	ut_assert_console_end();
	ut_asserteq(0, count_fs_devs("ramfs"));
	ut_assertok(run_command("ls /mnt/a", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_ramfs, UTF_SCAN_FDT);

/* Test the failures which the mount command reports */
static int dm_test_vfs_mount_err(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* a mount point which is in use already */
	ut_asserteq(1, run_command("mount hostfs /host", 0));
	ut_assert_nextline("mount failed: -16: Device or resource busy");
	ut_assert_console_end();

	/* a device which is not there */
	ut_asserteq(1, run_command("mount nodev /other", 0));
	ut_assert_nextline("mount failed: -19: No such device");
	ut_assert_console_end();

	/* a device with no mount point */
	ut_asserteq(1, run_command("mount hostfs", 0));
	ut_assert_nextline("mount failed: -22: Invalid argument");
	ut_assert_console_end();

	/* an option the command does not have shows the usage message */
	ut_asserteq(1, run_command("mount -z", 0));
	ut_assert_nextline("mount - mount a filesystem");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Usage:");
	ut_assert_skip_to_line(
		"    - Mount everything listed in the 'fstab' variable");
	ut_assert_console_end();

	/* -t without a type does the same */
	ut_asserteq(1, run_command("mount -t", 0));
	ut_assert_nextline("mount - mount a filesystem");
	ut_assert_skip_to_line(
		"    - Mount everything listed in the 'fstab' variable");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mount_err, UTF_SCAN_FDT);

/* Test the VFS layer using the 'fs' command */
static int dm_test_vfs_cmd(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* Mount the sandbox FS at /host */
	ut_assertok(run_command("fs mount hostfs /host", 0));
	ut_assert_console_end();

	/* Verify it appears in the mount list */
	ut_assertok(run_command("fs mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("/host");
	ut_assert_console_end();

	/* Root should show the "host" mount point */
	ut_assertok(run_command("fs ls /", 0));
	ut_assert_nextline("dev/     host/");
	ut_assert_console_end();

	/* Listing /host should show sandbox directory contents */
	ut_assertok(run_command("fs ls /host", 0));
	ut_assert_skip_to_linen("Kbuild");
	console_record_reset_enable();

	/* Unmount */
	ut_assertok(run_command("fs umount /host", 0));
	ut_assert_console_end();

	/* Mount list should now hold only /dev */
	ut_assertok(run_command("fs mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();

	/* -a unmounts everything but /dev, even with nothing mounted */
	ut_assertok(run_command("fs mount hostfs /host", 0));
	ut_assertok(run_command("fs mount hostfs /other", 0));
	ut_assertok(run_command("fs umount -a", 0));
	ut_assert_console_end();
	ut_assertok(run_command("fs mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();
	ut_assertok(run_command("fs umount -a", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cmd, UTF_SCAN_FDT);

/* Test the errors and the usage message of the 'fs' command */
static int dm_test_vfs_cmd_err(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	/* the command needs a sub-command */
	ut_asserteq(1, run_command("fs", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_nextline_empty();
	ut_assert_nextline("Usage:");
	ut_assert_nextline(
		"fs mount [<dev> <mountpoint>]  - list or create mounts");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* a sub-command which does not exist shows the same message */
	ut_asserteq(1, run_command("fs nosuch", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* mount needs a mount point as well as a device */
	ut_asserteq(1, run_command("fs mount hostfs", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* the mount point must be an absolute path */
	ut_asserteq(1, run_command("fs mount hostfs host", 0));
	ut_assert_nextline("fs mount failed: -22: Invalid argument");
	ut_assert_console_end();

	/* a device which is not there */
	ut_asserteq(1, run_command("fs mount nodev /host", 0));
	ut_assert_nextline("fs mount failed: -19: No such device");
	ut_assert_console_end();

	ut_assertok(run_command("fs mount hostfs /host", 0));
	ut_assert_console_end();

	/* a mount point which is in use */
	ut_asserteq(1, run_command("fs mount hostfs /host", 0));
	ut_assert_nextline("fs mount failed: -16: Device or resource busy");
	ut_assert_console_end();

	/* umount needs a mount point */
	ut_asserteq(1, run_command("fs umount", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* a path which is not a mount point */
	ut_asserteq(1, run_command("fs umount /host/doc", 0));
	ut_assert_nextline("fs umount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* ls on a path which is not there */
	ut_asserteq(1, run_command("fs ls /nosuch", 0));
	ut_assert_nextline(
		"Cannot list '/nosuch': -2: No such file or directory");
	ut_assert_console_end();

	/* ls on a file rather than a directory */
	ut_assertok(run_command("fs ls /host/Kbuild", 0));
	ut_assert_nextline("/host/Kbuild");
	ut_assert_console_end();

	/* cp needs both paths */
	ut_asserteq(1, run_command("fs cp /host/Kbuild", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* a source which is not there */
	ut_asserteq(1, run_command("fs cp /nosuch /host/.cp_err", 0));
	ut_assert_nextline(
		"Cannot open '/nosuch': -2: No such file or directory");
	ut_assert_console_end();

	/* a destination which cannot be created */
	ut_asserteq(1, run_command("fs cp /host/Kbuild /nodir/.cp_err", 0));
	ut_assert_nextline(
		"Cannot create '/nodir/.cp_err': -2: No such file or directory");
	ut_assert_console_end();

	/* an option which a sub-command does not have */
	ut_asserteq(1, run_command("fs mount -t ext4", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	ut_asserteq(1, run_command("fs ls -x", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	ut_asserteq(1, run_command("fs cp -x /host/Kbuild", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	/* umount takes -a and nothing else */
	ut_asserteq(1, run_command("fs umount -z", 0));
	ut_assert_nextline("fs - Filesystem operations");
	ut_assert_skip_to_line(
		"fs cp [-r] <src>... <dest>     - copy files");
	ut_assert_console_end();

	ut_assertok(run_command("fs umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cmd_err, UTF_SCAN_FDT);

/* Test current working directory */
static int dm_test_vfs_cwd(struct unit_test_state *uts)
{
	struct udevice *vfs, *fsdev, *dir;

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());
	vfs = vfs_root();
	ut_assertnonnull(vfs);

	/* Default cwd is "/" */
	ut_asserteq_str("/", vfs_getcwd());

	/* Mount sandbox FS at /host */
	ut_assertok(uclass_get_device_by_name(UCLASS_FS, "hostfs", &fsdev));
	ut_assertok(vfs_resolve(vfs, "/host", &dir));
	ut_assertok(vfs_mount(vfs, dir, fsdev));

	/* cd to /host */
	ut_assertok(vfs_chdir("/host"));
	ut_asserteq_str("/host", vfs_getcwd());

	/* ls with no path lists cwd (i.e. /host) */
	console_record_reset_enable();
	ut_assertok(run_command("ls", 0));
	ut_assert_skip_to_linen("Kbuild");
	console_record_reset_enable();

	/* cd back to root */
	ut_assertok(vfs_chdir("/"));
	ut_asserteq_str("/", vfs_getcwd());

	/* cd to non-existent path should fail */
	ut_asserteq(-ENOENT, vfs_chdir("/nowhere"));
	/* cwd should be unchanged */
	ut_asserteq_str("/", vfs_getcwd());

	/* a missing directory within a mounted filesystem fails too */
	ut_asserteq(-ENOENT, vfs_chdir("/host/nowhere"));
	ut_asserteq_str("/", vfs_getcwd());

	/* so does a regular file */
	ut_asserteq(-ENOTDIR, vfs_chdir("/host/README"));
	ut_asserteq_str("/", vfs_getcwd());

	ut_assertok(vfs_umount_path(vfs, "/host"));

	return 0;
}
DM_TEST(dm_test_vfs_cwd, UTF_SCAN_FDT);

/* Test umount -a */
static int dm_test_vfs_umount_all(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* Clean up any leftover mounts */
	run_command("umount -a", 0);
	console_record_reset_enable();

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();
	ut_assertok(run_command("mount hostfs /other", 0));
	ut_assert_console_end();

	/* Verify both mounts are there */
	ut_assertok(run_command("ls /", 0));
	ut_assert_nextline("dev/      host/     other/");
	ut_assert_console_end();

	/* Unmount all */
	ut_assertok(run_command("umount -a", 0));
	ut_assert_console_end();

	/*
	 * Mount point directory should still exist and only /dev is still
	 * mounted, as on Linux
	 */
	console_record_reset_enable();
	vfs_print_mounts();
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_umount_all, UTF_SCAN_FDT);

/* Check the usage message of the umount command */
static int check_umount_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("umount - unmount a filesystem");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Usage:");
	ut_assert_nextline("umount <mountpoint> | -a");
	ut_assert_nextline(
		"    - Unmount the filesystem at 'mountpoint', or all (-a)");
	if (IS_ENABLED(CONFIG_FS_DEVFS)) {
		ut_assert_nextline("umount <device>");
		ut_assert_nextline(
			"    - Unmount the filesystem on a device in /dev, wherever it is");
	}
	ut_assert_console_end();

	return 0;
}

/* Test the failures which the umount command reports */
static int dm_test_vfs_umount_err(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* the command needs a mount point, or -a */
	ut_asserteq(1, run_command("umount", 0));
	ut_assertok(check_umount_usage(uts));

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* a path inside the filesystem is not a mount point */
	ut_asserteq(1, run_command("umount /host/doc", 0));
	ut_assert_nextline("umount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* nor is the root */
	ut_asserteq(1, run_command("umount /", 0));
	ut_assert_nextline("umount failed: -2: No such file or directory");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	/* the same mount point a second time */
	ut_asserteq(1, run_command("umount /host", 0));
	ut_assert_nextline("umount failed: -2: No such file or directory");
	ut_assert_console_end();

	/* -a with nothing mounted is not a failure */
	ut_assertok(run_command("umount -a", 0));
	ut_assert_console_end();

	/* an option the command does not have shows the usage message */
	ut_asserteq(1, run_command("umount -z", 0));
	ut_assertok(check_umount_usage(uts));

	return 0;
}
DM_TEST(dm_test_vfs_umount_err, UTF_SCAN_FDT);

/* Test cd and pwd commands */
static int dm_test_vfs_cd(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Default cwd is root */
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/");
	ut_assert_console_end();

	/* cd to an absolute path */
	ut_assertok(run_command("cd /host", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/host");
	ut_assert_console_end();

	/* ls without a path should list cwd */
	ut_assertok(run_command("ls", 0));
	ut_assert_skip_to_linen("Kbuild");
	console_record_reset_enable();

	/* Test relative file access from cwd */
	ut_assertok(run_command("cd /host", 0));
	ut_assert_console_end();

	/* a relative path moves down from the current directory */
	ut_assertok(run_command("cd doc", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/host/doc");
	ut_assert_console_end();
	ut_assertok(run_command("cd ..", 0));
	ut_assert_console_end();

	/* 'cat Kbuild' should resolve to /host/Kbuild */
	ut_assertok(run_command("cat Kbuild", 0));
	ut_assert_skip_to_linen("# SPDX");
	console_record_reset_enable();

	/* cd .. should go back to root */
	ut_assertok(run_command("cd ..", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/");
	ut_assert_console_end();

	/* cd .. at root stays at root */
	ut_assertok(run_command("cd ..", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/");
	ut_assert_console_end();

	/* . is a no-op */
	ut_assertok(run_command("cd /host", 0));
	ut_assert_console_end();
	ut_assertok(run_command("cd .", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/host");
	ut_assert_console_end();

	/* pwd takes no arguments, so one shows the usage message */
	ut_asserteq(1, run_command("pwd -x", 0));
	ut_assert_nextline("pwd - print working directory");
	ut_assert_skip_to_line("    - Print the current VFS working directory");
	ut_assert_console_end();

	/* cd back to root and umount */
	ut_assertok(run_command("cd /", 0));
	ut_assert_console_end();
	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cd, UTF_SCAN_FDT);

/* Test the paths which cd refuses */
static int dm_test_vfs_cd_err(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	ut_assertok(run_command("cd /host", 0));
	ut_assert_console_end();

	/* a path with no filesystem mounted behind it */
	ut_asserteq(1, run_command("cd /nowhere", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();

	/* a directory which is not there, within a mounted filesystem */
	ut_asserteq(1, run_command("cd nowhere", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();

	/* a regular file is not a directory */
	ut_asserteq(1, run_command("cd /host/README", 0));
	ut_assert_nextline("Error: -20: Not a directory");
	ut_assert_console_end();

	/* the working directory survives all of them */
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/host");
	ut_assert_console_end();

	/* with no argument cd returns to the root */
	ut_assertok(run_command("cd", 0));
	ut_assert_console_end();
	ut_assertok(run_command("pwd", 0));
	ut_assert_nextline("/");
	ut_assert_console_end();

	/* cd has no options, so one shows the usage message */
	ut_asserteq(1, run_command("cd -x", 0));
	ut_assert_nextline("cd - change working directory");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Usage:");
	ut_assert_nextline("cd [<path>]");
	ut_assert_nextline("    - Change to 'path' in the VFS (default /)");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cd_err, UTF_SCAN_FDT);

/* Test multi-component path resolution (files in subdirectories) */
static int dm_test_vfs_path(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* stat a file in a subdirectory */
	ut_assertok(run_command("stat /host/cmd/vfs.c", 0));
	ut_assert_nextline("  File: vfs.c");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: regular file");
	console_record_reset_enable();

	/* load from a subdirectory */
	ut_assertok(run_command("load 1000000 /host/cmd/vfs.c", 0));
	ut_assert_nextlinen("%s", "");
	ut_assert_console_end();

	/* ls a nested subdirectory */
	ut_assertok(run_command("ls /host/arch", 0));
	ut_assert_skip_to_linen("arm/");
	console_record_reset_enable();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_path, UTF_SCAN_FDT);

/* Test the cp command via VFS */
static int dm_test_vfs_cp(struct unit_test_state *uts)
{
	char buf[32];

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());
	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Write a source file */
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /host/.cp_src 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assert_console_end();

	/* Copy it */
	ut_assertok(run_command("fs cp /host/.cp_src /host/.cp_dst", 0));
	ut_assert_nextline("5 bytes copied");
	ut_assert_console_end();

	/* Read back the copy and verify */
	memset(map_sysmem(0x2000, 8), 0, 8);
	ut_assertok(run_command("load 2000 /host/.cp_dst", 0));
	ut_assert_nextline("5 bytes read");
	ut_assert_console_end();

	memcpy(buf, map_sysmem(0x2000, 5), 5);
	buf[5] = '\0';
	ut_asserteq_str("hello", buf);

	os_unlink(".cp_src");
	os_unlink(".cp_dst");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cp, UTF_SCAN_FDT);

/* Test the rm command via VFS */
static int dm_test_vfs_rm(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a file to delete */
	memcpy(map_sysmem(0x1000, 4), "test", 4);
	ut_assertok(run_command("save 1000 /host/.rm_test 4", 0));
	ut_assert_nextline("4 bytes written");
	ut_assert_console_end();

	/* Verify it exists */
	ut_assertok(run_command("stat /host/.rm_test", 0));
	ut_assert_nextline("  File: .rm_test");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: regular file");
	console_record_reset_enable();

	/* Delete it */
	ut_assertok(run_command("rm /host/.rm_test", 0));
	ut_assert_console_end();

	/* Verify it is gone */
	ut_asserteq(1, run_command("stat /host/.rm_test", 0));
	console_record_reset_enable();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_rm, UTF_SCAN_FDT);

/* Test the mv command via VFS */
static int dm_test_vfs_mv(struct unit_test_state *uts)
{
	char buf[8];

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a file */
	memcpy(map_sysmem(0x1000, 6), "moved!", 6);
	ut_assertok(run_command("save 1000 /host/.mv_src 6", 0));
	ut_assert_nextline("6 bytes written");
	ut_assert_console_end();

	/* Rename it */
	ut_assertok(run_command("mv /host/.mv_src /host/.mv_dst", 0));
	ut_assert_console_end();

	/* Old name should be gone */
	ut_asserteq(1, run_command("stat /host/.mv_src", 0));
	console_record_reset_enable();

	/* New name should have the data */
	memset(map_sysmem(0x2000, 8), 0, 8);
	ut_assertok(run_command("load 2000 /host/.mv_dst", 0));
	ut_assert_nextline("6 bytes read");
	ut_assert_console_end();

	memcpy(buf, map_sysmem(0x2000, 6), 6);
	buf[6] = '\0';
	ut_asserteq_str("moved!", buf);

	os_unlink(".mv_dst");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mv, UTF_SCAN_FDT);

/* Test the mkdir command via VFS */
static int dm_test_vfs_mkdir(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	os_rmdir(".vfs_test_dir");

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a directory */
	ut_assertok(run_command("mkdir /host/.vfs_test_dir", 0));
	ut_assert_console_end();

	/* Verify it appears in ls */
	ut_assertok(run_command("stat /host/.vfs_test_dir", 0));
	ut_assert_nextline("  File: .vfs_test_dir");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: directory");
	console_record_reset_enable();

	/* Clean up */
	os_rmdir(".vfs_test_dir");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mkdir, UTF_SCAN_FDT);

/* Test the -r and -f options of the rm command, and several paths */
static int dm_test_vfs_rm_opts(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assertok(run_command("rm -rf /host/.rm_opts", 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("rm", 0));
	ut_assert_nextlinen("rm - delete files");
	console_record_reset_enable();
	ut_asserteq(1, run_command("rm -x /host/.rm_opts", 0));
	console_record_reset_enable();

	/* Set up a tree: a directory with two files and a subdirectory */
	ut_assertok(run_command("mkdir /host/.rm_opts /host/.rm_opts/sub", 0));
	memcpy(map_sysmem(0x1000, 4), "test", 4);
	ut_assertok(run_command("save 1000 /host/.rm_opts/a 4", 0));
	ut_assertok(run_command("save 1000 /host/.rm_opts/b 4", 0));
	ut_assertok(run_command("save 1000 /host/.rm_opts/sub/c 4", 0));
	console_record_reset_enable();

	/* A directory needs -r, and a missing path is an error without -f */
	ut_asserteq(1, run_command("rm /host/.rm_opts", 0));
	ut_assert_nextlinen("Cannot remove '/host/.rm_opts': ");
	ut_assert_console_end();
	ut_asserteq(1, run_command("rm /host/.rm_none /host/.rm_opts/a", 0));
	ut_assert_nextline(
		"Cannot remove '/host/.rm_none': -2: No such file or directory");
	ut_assert_console_end();
	ut_asserteq(1, run_command("stat /host/.rm_opts/a", 0));
	console_record_reset_enable();
	ut_assertok(run_command("rm -f /host/.rm_none", 0));
	ut_assert_console_end();

	/* A mount point is not removed */
	ut_asserteq(1, run_command("rm -r /host", 0));
	ut_assert_nextline(
		"Cannot remove '/host': -16: Device or resource busy");
	ut_assert_console_end();

	ut_assertok(run_command("rm -r /host/.rm_opts", 0));
	ut_assert_console_end();
	ut_asserteq(1, run_command("stat /host/.rm_opts", 0));
	console_record_reset_enable();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_rm_opts, UTF_SCAN_FDT);

/* Test the -p option of the mkdir command, and several paths */
static int dm_test_vfs_mkdir_opts(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("mkdir", 0));
	ut_assert_nextlinen("mkdir - create directories");
	console_record_reset_enable();

	/* The parent must exist, unless -p is used */
	ut_asserteq(1, run_command("mkdir /host/.mkdir_opts/a/b", 0));
	ut_assert_nextline("Cannot create '/host/.mkdir_opts/a/b': "
			   "-2: No such file or directory");
	ut_assert_console_end();
	ut_assertok(run_command(
		"mkdir -p /host/.mkdir_opts/a/b /host/.mkdir_opts/c", 0));
	ut_assert_console_end();
	ut_assertok(run_command("test -d /host/.mkdir_opts/a/b", 0));
	ut_assertok(run_command("test -d /host/.mkdir_opts/c", 0));

	/* It is only an error for the directory to exist without -p */
	ut_asserteq(1, run_command("mkdir /host/.mkdir_opts/c", 0));
	ut_assert_nextline(
		"Cannot create '/host/.mkdir_opts/c': -17: File exists");
	ut_assert_console_end();
	ut_assertok(run_command("mkdir -p /host/.mkdir_opts/c", 0));
	ut_assert_console_end();

	/* A file in the path is an error */
	memcpy(map_sysmem(0x1000, 4), "test", 4);
	ut_assertok(run_command("save 1000 /host/.mkdir_opts/f 4", 0));
	console_record_reset_enable();
	ut_asserteq(1, run_command("mkdir -p /host/.mkdir_opts/f/d", 0));
	ut_assert_nextline(
		"Cannot create '/host/.mkdir_opts/f/d': -20: Not a directory");
	ut_assert_console_end();

	/* A relative path works too */
	ut_assertok(run_command("cd /host/.mkdir_opts", 0));
	ut_assertok(run_command("mkdir -p x/y", 0));
	ut_assertok(run_command("test -d /host/.mkdir_opts/x/y", 0));
	ut_assertok(run_command("cd /", 0));
	ut_assert_console_end();

	ut_assertok(run_command("rm /host/.mkdir_opts/f", 0));
	ut_assertok(run_command("rmdir /host/.mkdir_opts/x/y "
				"/host/.mkdir_opts/x /host/.mkdir_opts/a/b "
				"/host/.mkdir_opts/a /host/.mkdir_opts/c "
				"/host/.mkdir_opts", 0));
	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_mkdir_opts, UTF_SCAN_FDT);

/* Test that a file is released when closed */
static int dm_test_vfs_file_close(struct unit_test_state *uts)
{
	struct udevice *fil;
	char buf[5];

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();
	ut_asserteq(0, uclass_id_count(UCLASS_FILE));

	/* Commands close the files which they open */
	memcpy(map_sysmem(0x1000, 4), "test", 4);
	ut_assertok(run_command("save 1000 /host/.close_test 4", 0));
	ut_assert_nextline("4 bytes written");
	ut_assertok(run_command("load 2000 /host/.close_test", 0));
	ut_assert_nextline("4 bytes read");
	ut_assertok(run_command("cat /host/.close_test", 0));
	ut_assert_nextline("test");
	ut_assertok(run_command("fs cp /host/.close_test /host/.close_test2",
				0));
	ut_assert_nextline("4 bytes copied");
	ut_assert_console_end();
	ut_asserteq(0, uclass_id_count(UCLASS_FILE));

	/* A file which is opened stays until it is closed */
	ut_assertok(vfs_open_file("/host/.close_test", DIR_O_RDONLY, &fil));
	ut_asserteq(1, uclass_id_count(UCLASS_FILE));
	ut_asserteq(4, file_read(fil, buf, 4));
	ut_asserteq_mem("test", buf, 4);
	ut_assertok(file_close(fil));
	ut_asserteq(0, uclass_id_count(UCLASS_FILE));

	ut_assertok(run_command("rm /host/.close_test", 0));
	ut_assertok(run_command("rm /host/.close_test2", 0));
	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_file_close, UTF_SCAN_FDT);

/* Test the rmdir command via VFS */
static int dm_test_vfs_rmdir(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	os_unlink(".vfs_rmdir1/file");
	os_rmdir(".vfs_rmdir1");
	os_rmdir(".vfs_rmdir2");

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	ut_asserteq(1, run_command("rmdir", 0));
	ut_assert_nextlinen("rmdir - remove empty directories");
	console_record_reset_enable();

	ut_assertok(run_command("mkdir /host/.vfs_rmdir1", 0));
	ut_assertok(run_command("mkdir /host/.vfs_rmdir2", 0));
	memcpy(map_sysmem(0x1000, 4), "test", 4);
	ut_assertok(run_command("save 1000 /host/.vfs_rmdir1/file 4", 0));
	ut_assert_nextline("4 bytes written");
	ut_assert_console_end();

	/* The first is not empty, but the second is still removed */
	ut_asserteq(1, run_command("rmdir /host/.vfs_rmdir1 /host/.vfs_rmdir2",
				   0));
	ut_assert_nextline(
		"Cannot remove '/host/.vfs_rmdir1': -39: Directory not empty");
	ut_assert_console_end();
	ut_asserteq(1, run_command("stat /host/.vfs_rmdir2", 0));
	console_record_reset_enable();

	/* A file is not a directory */
	ut_asserteq(1, run_command("rmdir /host/.vfs_rmdir1/file", 0));
	ut_assert_nextline(
		"Cannot remove '/host/.vfs_rmdir1/file': -20: Not a directory");
	ut_assert_console_end();

	/* Nor is something which does not exist */
	ut_asserteq(1, run_command("rmdir /host/.vfs_rmdir2", 0));
	ut_assert_nextline(
		"Cannot remove '/host/.vfs_rmdir2': -2: No such file or directory");
	ut_assert_console_end();

	ut_assertok(run_command("rm /host/.vfs_rmdir1/file", 0));
	ut_assertok(run_command("rmdir /host/.vfs_rmdir1", 0));
	ut_assert_console_end();
	ut_asserteq(1, run_command("stat /host/.vfs_rmdir1", 0));
	console_record_reset_enable();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_rmdir, UTF_SCAN_FDT);

/* Test symlink following and readlink */
static int dm_test_vfs_symlink(struct unit_test_state *uts)
{
	char *buf;

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	os_unlink(".vfs_test_link");
	buf = map_sysmem(0x10000, 0x21);

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a symlink */
	ut_assertok(os_symlink("README", ".vfs_test_link"));

	/* stat shows it as a symbolic link with target */
	ut_assertok(run_command("stat /host/.vfs_test_link", 0));
	ut_assert_nextline("  File: .vfs_test_link");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: symbolic link");
	ut_assert_nextline("  Link: README");
	ut_assert_console_end();

	/* load follows the symlink transparently */
	memset(buf, '\0', 0x21);
	ut_assertok(run_command("load 10000 /host/.vfs_test_link 20", 0));
	ut_assert_nextline("32 bytes read");
	ut_assert_console_end();
	ut_asserteq_str("# SPDX-License-Ident" "ifier: GPL-2", buf);

	/* Clean up */
	os_unlink(".vfs_test_link");
	unmap_sysmem(buf);

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_symlink, UTF_SCAN_FDT);

/* Test source command with VFS path */
static int dm_test_vfs_source(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a simple script that sets an env var */
	memcpy(map_sysmem(0x1000, 18), "setenv vfs_test ok", 18);
	ut_assertok(run_command("save 1000 /host/.vfs_script 12", 0));
	ut_assert_nextline("18 bytes written");
	ut_assert_console_end();

	/* Run it via source */
	ut_assertok(run_command("source /host/.vfs_script", 0));
	ut_assert_nextlinen("## Executing script");
	ut_assert_console_end();

	/* Verify the env var was set */
	ut_asserteq_str("ok", env_get("vfs_test"));

	os_unlink(".vfs_script");
	env_set("vfs_test", NULL);

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_source, UTF_SCAN_FDT);

/* Test the ln command via VFS */
static int dm_test_vfs_ln(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	os_unlink(".ln_test");

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Create a symlink */
	ut_assertok(run_command("ln README /host/.ln_test", 0));
	ut_assert_console_end();

	/* Verify it is a symlink pointing to README */
	ut_assertok(run_command("stat /host/.ln_test", 0));
	ut_assert_nextline("  File: .ln_test");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: symbolic link");
	ut_assert_nextline("  Link: README");
	ut_assert_console_end();

	os_unlink(".ln_test");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_ln, UTF_SCAN_FDT);

/* Test the tree command via VFS */
static int dm_test_vfs_tree(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* tree should show the root with host mount */
	ut_assertok(run_command("tree /", 0));
	ut_assert_nextline("/");
	ut_assert_skip_to_linen("    host/");
	console_record_reset_enable();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_tree, UTF_SCAN_FDT);

#define TREE_DIR	"/host/.tree_test"

/* Test the tree command on a directory of its own */
static int dm_test_vfs_tree_dirs(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* clear up after a run which stopped part-way, then build the tree */
	ut_assertok(run_command("rm -rf " TREE_DIR, 0));
	ut_assert_console_end();
	ut_assertok(run_command("mkdir -p " TREE_DIR "/a/b/c", 0));
	ut_assert_console_end();

	/* the directory named and the two levels below it, but no more */
	ut_assertok(run_command("tree " TREE_DIR, 0));
	ut_assert_nextline(TREE_DIR);
	ut_assert_nextline("    a/");
	ut_assert_nextline("        b/");
	ut_assert_console_end();

	/* a relative path is resolved against the working directory */
	ut_assertok(run_command("cd " TREE_DIR, 0));
	ut_assert_console_end();
	ut_assertok(run_command("tree a", 0));
	ut_assert_nextline(TREE_DIR "/a");
	ut_assert_nextline("    b/");
	ut_assert_nextline("        c/");
	ut_assert_console_end();
	ut_assertok(run_command("cd /", 0));
	ut_assert_console_end();

	/* a path which is not there */
	ut_asserteq(1, run_command("tree /host/nowhere", 0));
	ut_assert_nextline("/host/nowhere");
	ut_assert_nextline("tree failed: -2: No such file or directory");
	ut_assert_console_end();

	/* a path which is not a directory */
	ut_asserteq(1, run_command("tree /host/README", 0));
	ut_assert_nextline("/host/README");
	ut_assert_nextline("tree failed: -20: Not a directory");
	ut_assert_console_end();

	ut_assertok(run_command("rm -r " TREE_DIR, 0));
	ut_assert_console_end();

	/* tree has no options, so one shows the usage message */
	ut_asserteq(1, run_command("tree -x", 0));
	ut_assert_nextline("tree - list directory tree");
	ut_assert_skip_to_line(
		"    - Recursively list directory tree (max 3 levels deep)");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_tree_dirs, UTF_SCAN_FDT);

/* Test 'test -f' and 'test -d' with VFS paths */
static int dm_test_vfs_test(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* -f should succeed for regular files */
	ut_assertok(run_command("test -f /host/README", 0));

	/* -f should fail for directories */
	ut_asserteq(1, run_command("test -f /host/cmd", 0));

	/* -d should succeed for directories */
	ut_assertok(run_command("test -d /host/cmd", 0));

	/* -d should fail for regular files */
	ut_asserteq(1, run_command("test -d /host/README", 0));

	/* Both should fail for non-existent paths */
	ut_asserteq(1, run_command("test -f /host/nonexistent", 0));
	ut_asserteq(1, run_command("test -d /host/nonexistent", 0));

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_test, UTF_SCAN_FDT);

/* Test mount -a (automount from fstab env) */
static int dm_test_vfs_fstab(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* with no 'fstab' variable there is nothing to mount */
	env_set("fstab", NULL);
	ut_asserteq(1, run_command("mount -a", 0));
	ut_assert_nextline("No 'fstab' environment variable set");
	ut_assert_nextline("mount failed: -2: No such file or directory");
	ut_assert_console_end();

	env_set("fstab", "hostfs /host");
	ut_assertok(run_command("mount -a", 0));
	ut_assert_console_end();

	/* Verify mount worked */
	ut_assertok(run_command("ls /", 0));
	ut_assert_nextline("dev/     host/");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	env_set("fstab", NULL);

	return 0;
}
DM_TEST(dm_test_vfs_fstab, UTF_SCAN_FDT);

/* Test the df command on an ext4 mount */
static int dm_test_vfs_df(struct unit_test_state *uts)
{
	struct udevice *dev, *blk;
	struct blk_desc *desc;
	char fname[256];

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(os_persistent_file(fname, sizeof(fname), "2MB.ext2.img"));

	ut_assertok(host_create_device("dftest", true, DEFAULT_BLKSZ, &dev));
	ut_assertok(host_attach_file(dev, fname));
	ut_assertok(blk_get_from_parent(dev, &blk));
	ut_assertok(device_probe(blk));
	desc = dev_get_uclass_plat(blk);

	ut_assertok(run_commandf("mount host %x:0 /df", desc->devnum));
	ut_assert_console_end();

	ut_assertok(run_command("df /df", 0));
	ut_assert_nextline(DF_HEADER);
	ut_assert_nextlinen("/df");
	ut_assert_console_end();

	/* df with no args should list the root and then all mounts */
	ut_assertok(run_command("df", 0));
	ut_assert_nextline(DF_HEADER);
	ut_assert_nextlinen("/                  1024");
	ut_assert_skip_to_linen("/df");
	console_record_reset_enable();

	/* the host filesystem reports the usage of the host's own one */
	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();
	ut_assertok(run_command("df", 0));
	ut_assert_nextline(DF_HEADER);
	ut_assert_nextlinen("/                  1024");
	ut_assert_nextline("/dev                  -          -          -          -");
	ut_assert_nextlinen("/df");
	ut_assert_nextline_regex("^/host +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+$");
	ut_assert_console_end();

	ut_assertok(run_command("df /host", 0));
	ut_assert_nextline(DF_HEADER);
	ut_assert_nextline_regex("^/host +[0-9]+ +[0-9]+ +[0-9]+ +[0-9]+  ");
	ut_assert_console_end();

	/* so does a path with no filesystem mounted behind it */
	ut_asserteq(1, run_command("df /nowhere", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();

	/* df has no options, so one shows the usage message */
	ut_asserteq(1, run_command("df -x", 0));
	ut_assert_nextline("df - show filesystem usage");
	ut_assert_nextline("%s", "");
	ut_assert_nextline("Usage:");
	ut_assert_nextline("df [<path>]");
	ut_assert_nextline(
		"    - Show usage for the filesystem at 'path', or all mounts");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	ut_assertok(run_command("umount /df", 0));
	ut_assert_console_end();

	ut_assertok(host_detach_file(dev));
	ut_assertok(device_unbind(dev));

	return 0;
}
DM_TEST(dm_test_vfs_df, UTF_SCAN_FDT);

/* Test cross-filesystem copy (hostfs ↔ ext4) */
static int dm_test_vfs_cross_cp(struct unit_test_state *uts)
{
	struct udevice *dev, *blk;
	struct blk_desc *desc;
	struct fs_dirent dent;

	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());
	char fname[256];

	ut_assertok(os_persistent_file(fname, sizeof(fname), "2MB.ext2.img"));

	ut_assertok(host_create_device("cptest", true, DEFAULT_BLKSZ, &dev));
	ut_assertok(host_attach_file(dev, fname));
	ut_assertok(blk_get_from_parent(dev, &blk));
	ut_assertok(device_probe(blk));
	desc = dev_get_uclass_plat(blk);

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();
	ut_assertok(run_commandf("mount host %x:0 /mnt", desc->devnum));
	ut_assert_console_end();

	/* Copy hostfs -> ext4 */
	ut_assertok(run_command("fs cp /host/Kbuild /mnt/Kbuild", 0));
	console_record_reset_enable();

	/* Verify the copy exists on ext4 */
	ut_assertok(vfs_stat("/mnt/Kbuild", &dent));
	ut_asserteq(FS_DT_REG, dent.type);
	ut_assert(dent.size > 0);

	/* Copy ext4 -> hostfs */
	ut_assertok(run_command("fs cp /mnt/Kbuild /host/.cross_cp_test", 0));
	console_record_reset_enable();

	/* Verify the copy exists on hostfs */
	ut_assertok(vfs_stat("/host/.cross_cp_test", &dent));
	ut_asserteq(FS_DT_REG, dent.type);
	ut_assert(dent.size > 0);

	os_unlink(".cross_cp_test");

	ut_assertok(run_command("umount /mnt", 0));
	ut_assert_console_end();
	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	ut_assertok(host_detach_file(dev));
	ut_assertok(device_unbind(dev));

	return 0;
}
DM_TEST(dm_test_vfs_cross_cp, UTF_SCAN_FDT);

/* Test the stat command via VFS */
static int dm_test_vfs_stat(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_VFS_EXTRA))
		return -EAGAIN;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* stat a regular file */
	ut_assertok(run_command("stat /host/README", 0));
	ut_assert_nextline("  File: README");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: regular file");
	console_record_reset_enable();

	/* stat a directory */
	ut_assertok(run_command("stat /host/cmd", 0));
	ut_assert_nextline("  File: cmd");
	ut_assert_nextlinen("  Size: ");
	ut_assert_nextline("  Type: directory");
	console_record_reset_enable();

	/* stat non-existent file */
	ut_asserteq(1, run_command("stat /host/does-not-exist", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();

	/* stat a mount point and the root */
	ut_assertok(run_command("stat /host", 0));
	ut_assert_nextline("  File: host");
	ut_assert_nextline("  Size: 0");
	ut_assert_nextline("  Type: directory");
	console_record_reset_enable();

	ut_assertok(run_command("stat /", 0));
	ut_assert_nextline("  File: /");
	ut_assert_nextline("  Size: 0");
	ut_assert_nextline("  Type: directory");
	console_record_reset_enable();

	ut_asserteq(1, run_command("stat /does-not-exist", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();

	/* stat has no options, so one shows the usage message */
	ut_asserteq(1, run_command("stat -x", 0));
	ut_assert_nextline("stat - display file status");
	ut_assert_skip_to_line(
		"    - Show type, size and timestamps of a file or directory");
	ut_assert_console_end();

	/* and it needs a path */
	ut_asserteq(1, run_command("stat", 0));
	ut_assert_nextline("stat - display file status");
	ut_assert_skip_to_line(
		"    - Show type, size and timestamps of a file or directory");
	ut_assert_console_end();

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_stat, UTF_SCAN_FDT);

/* Test the -f and -d operators in the test command */
static int dm_test_vfs_test_fd(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* -f should succeed for a regular file */
	ut_assertok(run_command("test -f /host/README", 0));

	/* -f should fail for a directory */
	ut_asserteq(1, run_command("test -f /host/cmd", 0));

	/* -d should succeed for a directory */
	ut_assertok(run_command("test -d /host/cmd", 0));

	/* -d should fail for a regular file */
	ut_asserteq(1, run_command("test -d /host/README", 0));

	/* Both should fail for non-existent paths */
	ut_asserteq(1, run_command("test -f /host/no-such-file", 0));
	ut_asserteq(1, run_command("test -d /host/no-such-dir", 0));

	/* -e takes a path too, at the end or before another operator */
	ut_assertok(run_command("test -e /host/README", 0));
	ut_assertok(run_command("test -e /host/cmd", 0));
	ut_asserteq(1, run_command("test -e /host/no-such-file", 0));
	ut_assertok(run_command("test -e /host/README -a -d /host/cmd", 0));
	ut_asserteq(1, run_command("test -e /host/no-such-file -o -f /host/cmd",
				   0));
	ut_assertok(run_command("test ! -e /host/no-such-file", 0));

	/* The form with an interface and device is still available */
	ut_assertok(run_command("test -e hostfs - README", 0));
	ut_asserteq(1, run_command("test -e hostfs - no-such-file", 0));

	/* -s needs something in the file */
	ut_assertok(run_command("test -s /host/README", 0));
	ut_asserteq(1, run_command("test -s /host/no-such-file", 0));

	/* -L is only true for a symbolic link, which -f does not follow */
	os_unlink(".vfs_test_L");
	ut_assertok(run_command("ln README /host/.vfs_test_L", 0));
	ut_assertok(run_command("test -L /host/.vfs_test_L", 0));
	ut_asserteq(1, run_command("test -f /host/.vfs_test_L", 0));
	ut_asserteq(1, run_command("test -L /host/README", 0));
	ut_assertok(run_command("rm /host/.vfs_test_L", 0));

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_test_fd, UTF_SCAN_FDT);

/**
 * check_cat_usage() - Check the usage message the cat command shows
 *
 * @uts: Test state
 * Return: 0 if OK, other value on error
 */
static int check_cat_usage(struct unit_test_state *uts)
{
	ut_assert_nextline("cat - print file to standard output");
	ut_assert_nextline_empty();

	/* the rest of the message is there only where the long help is */
	if (IS_ENABLED(CONFIG_SYS_LONGHELP)) {
		ut_assert_nextline("Usage:");
		ut_assert_nextline("cat <path>");
		ut_assert_nextline(
			"    - Print the contents of a file in the VFS");
	}
	ut_assert_console_end();

	return 0;
}

/* Test the cat command via VFS */
static int dm_test_vfs_cat_base(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Write a small file and cat it */
	memcpy(map_sysmem(0x1000, 11), "hello world", 11);
	ut_assertok(run_command("save 1000 /host/.cat_test 0xb", 0));
	ut_assert_nextlinen("11 bytes");
	ut_assert_console_end();

	ut_assertok(run_command("cat /host/.cat_test", 0));
	ut_assert_nextline("hello world");
	ut_assert_console_end();

	os_unlink(".cat_test");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cat_base, UTF_SCAN_FDT);

/* Test the cat command on a file larger than the buffer it reads through */
static int dm_test_vfs_cat_chunks(struct unit_test_state *uts)
{
	int size = CAT_LINE_LEN * CAT_LINES;
	char *buf;
	int i;

	ut_assertok(vfs_init());

	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* fill each line out to CAT_LINE_LEN, so every line is the same shape */
	buf = map_sysmem(0x1000, size + 1);
	for (i = 0; i < CAT_LINES; i++)
		sprintf(buf + i * CAT_LINE_LEN, "%-*s%03d\n",
			CAT_LINE_LEN - 4, "line", i);
	unmap_sysmem(buf);

	ut_assertok(run_commandf("save 1000 /host/.cat_chunks %x", size));
	ut_assert_nextline("%d bytes written", size);
	ut_assert_console_end();

	/*
	 * The command prints 0xfff bytes at a time, so a line falls across two
	 * of its chunks and the output shows they are joined
	 */
	ut_assertok(run_command("cat /host/.cat_chunks", 0));
	for (i = 0; i < CAT_LINES; i++)
		ut_assert_nextline("%-*s%03d", CAT_LINE_LEN - 4, "line", i);
	ut_assert_console_end();

	os_unlink(".cat_chunks");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_cat_chunks, UTF_SCAN_FDT);

/**
 * check_cat_error() - Check how the cat command reports a failure
 *
 * Without the error messages, cmd_process() reports the error instead
 *
 * @uts: Test state
 * @err: Error number the command meets
 * Return: 0 if OK, other value on error
 */
static int check_cat_error(struct unit_test_state *uts, int err)
{
	if (IS_ENABLED(CONFIG_CMD_ERR_MSG))
		ut_assert_nextline("Error: %dE", err);
	else
		ut_assert_nextline("cat: failed, err %d", err);
	ut_assert_console_end();

	return 0;
}

/* Test the cat command where the path names nothing it can print */
static int dm_test_vfs_cat_missing(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	ut_asserteq(1, run_command("cat /nosuchfile", 0));
	ut_assertok(check_cat_error(uts, -ENOENT));

	/* a directory is not a file, so the command refuses it */
	ut_assertok(run_command("mkdir /cat_dir", 0));
	ut_asserteq(1, run_command("cat /cat_dir", 0));
	ut_assertok(check_cat_error(uts, -EISDIR));

	ut_assertok(run_command("rmdir /cat_dir", 0));

	return 0;
}
DM_TEST(dm_test_vfs_cat_missing, UTF_SCAN_FDT);

/* Test the arguments the cat command refuses */
static int dm_test_vfs_cat_usage(struct unit_test_state *uts)
{
	ut_assertok(vfs_init());

	/* the command needs a path to print */
	ut_asserteq(1, run_command("cat", 0));
	ut_assertok(check_cat_usage(uts));

	/* it takes only the one path */
	ut_asserteq(1, run_command("cat /one /two", 0));
	ut_assertok(check_cat_usage(uts));

	/*
	 * The command takes no options, so one is refused before it runs,
	 * rather than being opened as a path
	 */
	if (IS_ENABLED(CONFIG_CMD_ARG_CHECK)) {
		ut_asserteq(1, run_command("cat -x", 0));
		ut_assertok(check_cat_usage(uts));
	}

	return 0;
}
DM_TEST(dm_test_vfs_cat_usage, UTF_SCAN_FDT);

/* Test save and load round-trip via VFS */
static int dm_test_vfs_save(struct unit_test_state *uts)
{
	char buf[32];

	ut_assertok(vfs_init());

	/* Mount hostfs */
	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* Write a known pattern to a temp file */
	memset(map_sysmem(0x1000, 16), 0, 16);
	memcpy(map_sysmem(0x1000, 11), "hello world", 11);
	ut_assertok(run_command("save 1000 /host/.vfs_test_tmp 0xb", 0));
	ut_assert_nextline("11 bytes written");
	ut_assert_console_end();

	/* Read it back and verify */
	memset(map_sysmem(0x2000, 16), 0, 16);
	ut_assertok(run_command("load 2000 /host/.vfs_test_tmp", 0));
	ut_assert_nextline("11 bytes read");
	ut_assert_console_end();

	memcpy(buf, map_sysmem(0x2000, 11), 11);
	buf[11] = '\0';
	ut_asserteq_str("hello world", buf);

	/* Clean up the temp file */
	os_unlink(".vfs_test_tmp");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	return 0;
}
DM_TEST(dm_test_vfs_save, UTF_SCAN_FDT);

/* Test that the size command reports the size of a file in the VFS */
static int dm_test_vfs_size(struct unit_test_state *uts)
{
	const char *val;
	char *old = NULL;

	/* the command sets 'filesize', so keep what the tests before it saw */
	val = env_get("filesize");
	if (val) {
		old = strdup(val);
		ut_assertnonnull(old);
	}

	ut_assertok(vfs_init());
	ut_assertok(run_command("mount hostfs /host", 0));
	ut_assert_console_end();

	/* write a file of a known length, then ask for its size */
	memcpy(map_sysmem(0x1000, 11), "hello world", 11);
	ut_assertok(run_command("save 1000 /host/.vfs_size_test 0xb", 0));
	ut_assert_nextline("11 bytes written");
	ut_assert_console_end();

	ut_assertok(run_command("size /host/.vfs_size_test", 0));
	ut_assert_console_end();
	ut_asserteq(11, env_get_hex("filesize", 0));

	/* the legacy form reaches the same file and must agree */
	ut_assertok(env_set("filesize", NULL));
	ut_assertok(run_command("size sandbox - .vfs_size_test", 0));
	ut_assert_console_end();
	ut_asserteq(11, env_get_hex("filesize", 0));

	/* a file which is not there leaves the variable alone */
	ut_asserteq(1, run_command("size /host/.vfs_size_missing", 0));
	ut_assert_nextline("Error: -2: No such file or directory");
	ut_assert_console_end();
	ut_asserteq(11, env_get_hex("filesize", 0));

	os_unlink(".vfs_size_test");

	ut_assertok(run_command("umount /host", 0));
	ut_assert_console_end();

	ut_assertok(env_set("filesize", old));
	free(old);

	return 0;
}
DM_TEST(dm_test_vfs_size, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test the legacy forms of the commands, which take an interface and device */
static int dm_test_vfs_legacy(struct unit_test_state *uts)
{
	/* nothing tidies up after a test which stops part-way */
	os_unlink(".vfs_legacy/file");
	os_rmdir(".vfs_legacy");
	ut_assertok(os_mkdir(".vfs_legacy", 0755));

	/* sandbox's own filesystem reaches the host's files with no device */
	memcpy(map_sysmem(0x1000, 11), "hello world", 11);
	ut_assertok(run_command("save sandbox - 1000 .vfs_legacy/file b", 0));
	ut_assert_nextlinen("11 bytes written in ");
	ut_assert_console_end();

	ut_assertok(run_command("size sandbox - .vfs_legacy/file", 0));
	ut_asserteq(11, env_get_hex("filesize", 0));
	ut_assert_console_end();

	/* the host lists '.' and '..' too, in an order of its own */
	ut_assertok(run_command("ls sandbox - .vfs_legacy", 0));
	ut_assert_skip_to_line("            11 file");
	console_record_reset_enable();

	/* such a filesystem may take something other than '-' */
	ut_assertok(run_command("size sandbox x .vfs_legacy/file", 0));
	ut_asserteq(11, env_get_hex("filesize", 0));
	ut_assert_console_end();

	ut_assertok(run_command("fstype sandbox -", 0));
	ut_assert_nextline("sandbox");
	ut_assert_console_end();

	/* a device after the name of an interface is the legacy form too */
	ut_asserteq(1, run_command("size mmc 9 file", 0));
	ut_assert_nextline("** Bad device specification mmc 9 **");
	ut_assert_nextline("Couldn't find partition mmc 9");
	ut_assert_console_end();

	/* but a path is a path, even if it looks like a device */
	ut_asserteq(1, run_command("ls fred 1", 0));
	ut_assert_nextline("Cannot list 'fred': -2: No such file or directory");
	ut_assert_nextline("Cannot list '1': -2: No such file or directory");
	ut_assert_console_end();

	os_unlink(".vfs_legacy/file");
	os_rmdir(".vfs_legacy");

	return 0;
}
DM_TEST(dm_test_vfs_legacy, UTF_SCAN_FDT | UTF_CONSOLE);

/* Test mounting a filesystem on a directory when it is first used */
static int dm_test_vfs_automount(struct unit_test_state *uts)
{
	if (!IS_ENABLED(CONFIG_CMD_AUTOMOUNT))
		return -EAGAIN;

	ut_assertok(vfs_init());

	/* there are none to start with */
	ut_assertok(run_command("automount", 0));
	ut_assert_console_end();

	ut_assertok(run_command(
		"automount -d /mnt/a 'mount -t ramfs $automount_path'", 0));
	ut_assertok(run_command("automount -l", 0));
	ut_assert_nextline("/mnt/a               mount -t ramfs $automount_path");
	ut_assert_console_end();

	/* listing the directory above does not mount anything */
	ut_assertok(run_command("ls /mnt", 0));
	ut_assert_nextline("a/");
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_console_end();

	/* using a path within it does, and only once */
	memcpy(map_sysmem(0x1000, 5), "hello", 5);
	ut_assertok(run_command("save 1000 /mnt/a/file 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_assertok(run_command("cat /mnt/a/file", 0));
	ut_assert_nextline("hello");
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("%-20s ramfs.", "/mnt/a");
	ut_assert_console_end();
	ut_assertnull(env_get("automount_path"));

	/* once unmounted, using the directory itself mounts it again */
	ut_assertok(run_command("umount /mnt/a", 0));
	ut_assertok(run_command("cd /mnt/a", 0));
	ut_assertok(run_command("cd /", 0));
	ut_assertok(run_command("mount", 0));
	ut_assert_nextline(DEV_MOUNT);
	ut_assert_nextlinen("%-20s ramfs.", "/mnt/a");
	ut_assert_console_end();
	ut_assertok(run_command("umount /mnt/a", 0));

	/* a command which fails, or which mounts nothing, is reported */
	ut_assertok(run_command("automount -d /mnt/b 'false'", 0));
	ut_asserteq(1, run_command("ls /mnt/b", 0));
	ut_assert_nextline("automount command 'false' failed");
	ut_assert_nextline("Cannot list '/mnt/b': -19: No such device");
	ut_assertok(run_command("automount /mnt/b 'echo hi'", 0));
	ut_asserteq(1, run_command("ls /mnt/b", 0));
	ut_assert_nextline("hi");
	ut_assert_nextline("automount command 'echo hi' did not mount anything");
	ut_assert_nextline("Cannot list '/mnt/b': -19: No such device");
	ut_assert_console_end();

	/* the command can use the directory itself */
	ut_assertok(run_command(
		"automount /mnt/b 'ls /mnt/b; mount -t ramfs /mnt/b'", 0));
	ut_assertok(run_command("ls /mnt/b", 0));
	ut_assertok(run_command("automount", 0));
	ut_assert_nextline("/mnt/a               mount -t ramfs $automount_path");
	ut_assert_nextline("/mnt/b               ls /mnt/b; mount -t ramfs /mnt/b");
	ut_assert_console_end();

	/* removing it leaves what is mounted */
	ut_assertok(run_command("automount -r /mnt/b", 0));
	ut_asserteq(1, run_command("automount -r /mnt/b", 0));
	ut_assert_nextline(
		"Cannot remove automount '/mnt/b': -2: No such file or directory");
	ut_assertok(run_command("automount", 0));
	ut_assert_nextlinen("/mnt/a ");
	ut_assert_console_end();
	ut_assertok(run_command("umount /mnt/b", 0));

	/* only a directory can have one */
	ut_asserteq(1, run_command("automount /nosuch 'true'", 0));
	ut_assert_nextline(
		"Cannot add automount '/nosuch': -2: No such file or directory");
	ut_assertok(run_command("save 1000 /file 5", 0));
	ut_assert_nextline("5 bytes written");
	ut_asserteq(1, run_command("automount /file 'true'", 0));
	ut_assert_nextline("Cannot add automount '/file': -20: Not a directory");
	ut_asserteq(1, run_command("automount /mnt", 0));
	ut_assert_nextlinen("automount - ");
	console_record_reset_enable();

	return 0;
}
DM_TEST(dm_test_vfs_automount, UTF_SCAN_FDT | UTF_CONSOLE);

#endif
