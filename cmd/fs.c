// SPDX-License-Identifier: GPL-2.0
/*
 * VFS-based filesystem commands - mount, umount, ls, load, save, size
 *
 * These replace the legacy commands in cmd/fs_legacy.c with versions that
 * use absolute paths through the virtual filesystem layer.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <alist.h>
#include <blk.h>
#include <command.h>
#include <ctype.h>
#include <dm.h>
#include <env.h>
#include <file.h>
#include <fs.h>
#include <fs_cmd.h>
#include <fs_legacy.h>
#include <getopt.h>
#include <malloc.h>
#include <mapmem.h>
#include <part.h>
#include <sort.h>
#include <vfs.h>
#include <dm/uclass.h>

/**
 * is_legacy_form() - Check whether a command is given an interface and device
 *
 * The legacy forms of the filesystem commands start with an interface and a
 * device, such as 'mmc 0:1', or with a filesystem which has no device and
 * whatever it takes in place of one, such as 'sandbox -' or '9p rootfs'. A
 * VFS path can look like a device only if the argument before it is the
 * name of an interface.
 *
 * @argc: Number of arguments, including the command name
 * @argv: Arguments
 * Return: true if the arguments start with an interface and a device
 */
static bool is_legacy_form(int argc, char *const argv[])
{
	const char *dev;

	if (argc < 3 || *argv[1] == '-' || strchr(argv[1], '/'))
		return false;

	dev = argv[2];
	if (fs_no_device(argv[1]) || !strcmp(dev, "-"))
		return true;
	if (blk_get_uclass_id(argv[1]) == UCLASS_INVALID || !isxdigit(*dev))
		return false;

	/* a device number in hex, perhaps followed by a partition */
	while (isxdigit(*dev))
		dev++;

	return !*dev || *dev == ':';
}

static int mount_handler(bool all, const char *type, int argc,
			 char *const argv[])
{
	struct udevice *vfs, *fsdev, *dir, *mnt;
	const char *subpath;
	int part_num, ret;

	vfs = vfs_root();
	if (!vfs)
		return -ENXIO;

	/* mount -a: process entries from 'fstab' env variable */
	if (all) {
		const char *fstab = env_get("fstab");
		char *buf, *entry, *next;

		if (!fstab) {
			cmd_err("No 'fstab' environment variable set\n");
			return -ENOENT;
		}

		buf = strdup(fstab);
		if (!buf)
			return -ENOMEM;

		for (entry = buf; entry; entry = next) {
			next = strchr(entry, ';');
			if (next)
				*next++ = '\0';

			/* Skip leading whitespace */
			while (*entry == ' ')
				entry++;
			if (!*entry)
				continue;

			run_commandf("mount %s", entry);
		}

		free(buf);
		return 0;
	}

	/* mount -t <type> <mountpoint> - a filesystem with no device */
	if (type && argc == 1)
		return fs_mount_nodev(type, argv[0]);

	/* mount -t <type> <interface> <dev:part> <mountpoint> */
	if (type) {
		struct disk_partition info;
		struct blk_desc *desc;

		if (argc < 3)
			return -EINVAL;

		ret = blk_get_device_part_str(argv[0], argv[1], &desc,
					      &info, 1);
		if (ret < 0)
			return ret;
		part_num = ret;

		return fs_mount_blkdev(type, desc, part_num, &info, argv[2]);
	}

	if (!argc) {
		vfs_print_mounts();
		return 0;
	}

	/* mount <iface> <dev:part> <mountpoint> - auto-detect type */
	if (argc == 3) {
		struct disk_partition info;
		struct blk_desc *desc;

		ret = blk_get_device_part_str(argv[0], argv[1], &desc,
					      &info, 1);
		if (ret < 0)
			return ret;
		part_num = ret;

		return fs_mount_blkdev_auto(desc, part_num, &info, argv[2]);
	}

	/* mount <dev> <mountpoint> - mount an existing UCLASS_FS device */
	if (argc < 2)
		return -EINVAL;

	/* Check if already mounted */
	ret = vfs_find_mount(vfs, argv[1], &mnt, &subpath);
	if (!ret && mnt && !*subpath)
		return -EBUSY;

	ret = uclass_get_device_by_name(UCLASS_FS, argv[0], &fsdev);
	if (ret)
		return ret;

	ret = vfs_resolve(vfs, argv[1], &dir);
	if (ret)
		return ret;

	return vfs_mount(vfs, dir, fsdev);
}

static int do_mount(struct getopt_state *gs)
{
	const char *type = NULL;
	bool all = false;
	int opt, ret;

	while ((opt = getopt(gs, "+at:")) > 0) {
		switch (opt) {
		case 'a':
			all = true;
			break;
		case 't':
			type = gs->arg;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	ret = mount_handler(all, type, gs->argc - gs->index,
			    gs->argv + gs->index);
	if (ret)
		return cmd_fail(ret, "mount failed: %dE\n", ret);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_GETOPT(
	mount,	6,	1,	do_mount,
	"mount a filesystem",
	"[<dev> <mountpoint>]\n"
	"    - With no args, list all mounts\n"
	"mount <iface> <dev:part> <mountpoint>\n"
	"    - Auto-detect and mount a filesystem\n"
	"mount -t <type> <iface> <dev:part> <mountpoint>\n"
	"    - Mount a specific filesystem type\n"
	"mount -t <type> <mountpoint>\n"
	"    - Mount a new filesystem which needs no device, e.g. ramfs\n"
	"mount -a\n"
	"    - Mount everything listed in the 'fstab' variable"
);

static int umount_handler(const char *path)
{
	struct udevice *vfs;

	vfs = vfs_root();
	if (!vfs)
		return -ENXIO;

	return vfs_umount_path(vfs, path);
}

static int do_umount(struct getopt_state *gs)
{
	bool all = false;
	int opt, ret;

	while ((opt = getopt(gs, "+a")) > 0) {
		switch (opt) {
		case 'a':
			all = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}

	if (all) {
		ret = vfs_umount_all();
	} else {
		const char *path = getopt_pop(gs);

		if (!path)
			return CMD_RET_USAGE;

		ret = umount_handler(path);
	}
	if (ret)
		return cmd_fail(ret, "umount failed: %dE\n", ret);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_GETOPT_COMPLETE(
	umount,	2,	1,	do_umount,
	"unmount a filesystem",
	"<mountpoint> | -a\n"
	"    - Unmount the filesystem at 'mountpoint', or all (-a)",
	vfs_cmd_complete
);

static int do_cd(struct getopt_state *gs)
{
	const char *path = gs->argc >= 2 ? gs->argv[1] : "/";
	int ret;

	ret = vfs_chdir(path);
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS_COMPLETE(
	cd,	2,	1,	do_cd,
	"change working directory",
	"[<path>]\n"
	"    - Change to 'path' in the VFS (default /)",
	vfs_cmd_complete
);

static int do_pwd(struct getopt_state *gs)
{
	printf("%s\n", vfs_getcwd());

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS(
	pwd,	1,	1,	do_pwd,
	"print working directory",
	"\n    - Print the current VFS working directory"
);

enum {
	/* Width of the listing, in characters */
	LS_WIDTH	= 80,
};

/**
 * enum ls_flags_t - Options for the ls command
 *
 * @LS_LONG: Show each entry on a line of its own, with its type and size
 * @LS_RECURSIVE: List each directory within, and so on
 * @LS_SHOWARG: Show the path of each directory before listing it
 */
enum ls_flags_t {
	LS_LONG		= BIT(0),
	LS_RECURSIVE	= BIT(1),
	LS_SHOWARG	= BIT(2),
};

/**
 * ls_mark() - Get the mark which shows the type of an entry
 *
 * @dent: Entry to check
 * Return: "/" for a directory, "@" for a symbolic link, otherwise ""
 */
static const char *ls_mark(const struct fs_dirent *dent)
{
	if (dent->type == FS_DT_DIR)
		return "/";
	if (dent->type == FS_DT_LNK)
		return "@";

	return "";
}

static int ls_cmp(const void *a, const void *b)
{
	const struct fs_dirent *da = a, *db = b;

	return strcmp(da->name, db->name);
}

/**
 * ls_read_dir() - Read the entries of a directory, sorted by name
 *
 * The '.' and '..' entries are left out
 *
 * @path: VFS path of the directory
 * @ents: Returns the entries, as an alist of struct fs_dirent, which the
 *	caller must uninit
 * Return: 0 if OK, -ve on error
 */
static int ls_read_dir(const char *path, struct alist *ents)
{
	struct fs_dirent dent;
	struct vfs_dir dir;
	int ret;

	alist_init_struct(ents, struct fs_dirent);
	ret = vfs_opendir(path, &dir);
	if (ret)
		return ret;
	while (!vfs_readdir(&dir, &dent)) {
		if (!strcmp(dent.name, ".") || !strcmp(dent.name, ".."))
			continue;
		if (!alist_add(ents, dent)) {
			ret = -ENOMEM;
			break;
		}
	}
	vfs_closedir(&dir);
	if (ret) {
		alist_uninit(ents);
		return ret;
	}
	qsort(ents->data, ents->count, sizeof(struct fs_dirent), ls_cmp);

	return 0;
}

/**
 * ls_show_columns() - Show the names of some entries in columns
 *
 * Each column is wide enough for the longest name, with a gap, and as many
 * fit across the listing as possible. Entries go across, then down.
 *
 * @ents: Entries to show, as an alist of struct fs_dirent
 */
static void ls_show_columns(struct alist *ents)
{
	const struct fs_dirent *dent;
	int width = 0, num, i = 0;

	alist_for_each(dent, ents) {
		int len = strlen(dent->name) + strlen(ls_mark(dent)) + 4;

		width = max(width, len);
	}
	num = max(LS_WIDTH / (width + 1), 1);

	alist_for_each(dent, ents) {
		char name[FS_DIRENT_NAME_LEN + 2];
		bool eol = i % num == num - 1 || i == ents->count - 1;

		snprintf(name, sizeof(name), "%s%s", dent->name, ls_mark(dent));
		if (eol)
			printf("%s\n", name);
		else
			printf("%-*s", width, name);
		i++;
	}
}

/**
 * ls_show_long() - Show an entry on a line of its own
 *
 * This shows the type ('d' for a directory, 'l' for a symbolic link, '-' for
 * a file), the size and the name, followed by the target of a link
 *
 * @path: VFS path of the entry, used to read a link
 * @name: Name to show
 * @dent: Entry to show
 */
static void ls_show_long(const char *path, const char *name,
			 const struct fs_dirent *dent)
{
	char target[FILE_MAX_PATH_LEN];
	char type = '-';

	if (dent->type == FS_DT_DIR)
		type = 'd';
	else if (dent->type == FS_DT_LNK)
		type = 'l';
	printf("%c %10llu %s", type, dent->size, name);
	if (dent->type == FS_DT_LNK &&
	    vfs_readlink(path, target, sizeof(target)) >= 0)
		printf(" -> %s", target);
	printf("\n");
}

/**
 * ls_path() - List a directory, or show a file
 *
 * @path: VFS path to list
 * @flags: Options to use (enum ls_flags_t)
 * Return: 0 if OK, -ve on error
 */
static int ls_path(const char *path, uint flags)
{
	const struct fs_dirent *ent;
	struct fs_dirent dent;
	struct alist ents;
	int ret;

	ret = vfs_stat(path, &dent);
	if (ret)
		return ret;
	if (dent.type != FS_DT_DIR) {
		if (flags & LS_LONG)
			ls_show_long(path, path, &dent);
		else
			printf("%s%s\n", path, ls_mark(&dent));
		return 0;
	}

	ret = ls_read_dir(path, &ents);
	if (ret)
		return ret;
	if (flags & LS_SHOWARG)
		printf("%s:\n", path);
	if (flags & LS_LONG) {
		alist_for_each(ent, &ents) {
			char *full = vfs_join(path, ent->name);

			if (!full) {
				ret = -ENOMEM;
				break;
			}
			ls_show_long(full, ent->name, ent);
			free(full);
		}
	} else {
		ls_show_columns(&ents);
	}

	/* A directory which cannot be listed does not stop the others */
	if (flags & LS_RECURSIVE) {
		alist_for_each(ent, &ents) {
			char *full;
			int err;

			if (ent->type != FS_DT_DIR)
				continue;
			full = vfs_join(path, ent->name);
			if (!full) {
				ret = -ENOMEM;
				break;
			}
			err = ls_path(full, flags);
			if (err) {
				cmd_err("Cannot list '%s': %dE\n", full, err);
				ret = ret ?: err;
			}
			free(full);
		}
	}
	alist_uninit(&ents);

	return ret;
}

int do_vfs_ls(struct getopt_state *gs)
{
	const char *path;
	int opt, ret, err;
	uint flags = 0;

	while ((opt = getopt(gs, "+lR")) > 0) {
		switch (opt) {
		case 'l':
			flags |= LS_LONG;
			break;
		case 'R':
			flags |= LS_RECURSIVE | LS_SHOWARG;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}
	ret = vfs_init();
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	if (gs->argc - gs->index > 1)
		flags |= LS_SHOWARG;
	path = getopt_pop(gs);
	if (!path)
		path = vfs_getcwd();
	do {
		err = ls_path(path, flags);
		if (err) {
			cmd_err("Cannot list '%s': %dE\n", path, err);
			ret = ret ?: err;
		}
	} while ((path = getopt_pop(gs)));
	if (ret)
		return CMD_RET_FAILURE;

	return CMD_RET_SUCCESS;
}

static int do_ls_cmd(struct getopt_state *gs)
{
	if (is_legacy_form(gs->argc, gs->argv))
		return do_ls(gs->argc, gs->argv, FS_TYPE_ANY);

	return do_vfs_ls(gs);
}

U_BOOT_CMD_GETOPT_COMPLETE(
	ls,	CONFIG_SYS_MAXARGS,	1,	do_ls_cmd,
	"list files in a directory (default cwd)",
	"[-lR] [<path>...]\n"
	"    - List the files in each 'path' in the VFS, or show a file\n"
	"      Directories end in '/' and symbolic links in '@'\n"
	"      -l  Show each file on a line, with its type, size and the\n"
	"          target of a link\n"
	"      -R  List the directories within each directory, and so on\n"
	"ls <interface> <dev[:part]> [directory]\n"
	"    - Legacy: list files on a block device",
	vfs_cmd_complete
);

#define COPY_BUF_SIZE	0x1000

/**
 * cp_file() - Copy a file
 *
 * @src: VFS path of the file to copy
 * @dst: VFS path of the copy, which is replaced if it exists
 * @totalp: Updated with the number of bytes copied
 * Return: 0 if OK, -ve on error
 */
static int cp_file(const char *src, const char *dst, long *totalp)
{
	struct file_uc_priv *uc_priv;
	struct udevice *sfil, *dfil;
	char buf[COPY_BUF_SIZE];
	loff_t remaining, pos;
	int ret;

	ret = vfs_open_file(src, DIR_O_RDONLY, &sfil);
	if (ret) {
		cmd_err("Cannot open '%s': %dE\n", src, ret);
		return ret;
	}

	ret = vfs_open_file(dst, DIR_O_WRONLY, &dfil);
	if (ret) {
		cmd_err("Cannot create '%s': %dE\n", dst, ret);
		file_close(sfil);
		return ret;
	}

	uc_priv = dev_get_uclass_priv(sfil);
	remaining = uc_priv->size;
	for (pos = 0; remaining > 0; ) {
		long chunk = min((loff_t)COPY_BUF_SIZE, remaining);
		long nread, nwritten;

		nread = file_read_at(sfil, buf, pos, chunk);
		if (nread <= 0) {
			ret = nread;
			cmd_err("Cannot read '%s': %dE\n", src, ret);
			break;
		}

		nwritten = file_write_at(dfil, buf, pos, nread);
		if (nwritten < 0) {
			ret = nwritten;
			cmd_err("Cannot write '%s': %dE\n", dst, ret);
			break;
		}

		pos += nread;
		remaining -= nread;
		*totalp += nwritten;
	}
	file_close(sfil);
	file_close(dfil);

	return ret;
}

/**
 * cp_path() - Copy a file, or a directory and what is in it
 *
 * @src: VFS path to copy
 * @dst: VFS path of the copy
 * @recursive: true to copy a directory, false to refuse
 * @totalp: Updated with the number of bytes copied
 * Return: 0 if OK, -ve on error
 */
static int cp_path(const char *src, const char *dst, bool recursive,
		   long *totalp)
{
	char rsrc[FILE_MAX_PATH_LEN], rdst[FILE_MAX_PATH_LEN];
	const struct fs_dirent *ent;
	struct fs_dirent dent;
	struct alist ents;
	int len, ret;

	ret = vfs_stat(src, &dent);
	if (ret) {
		cmd_err("Cannot open '%s': %dE\n", src, ret);
		return ret;
	}

	/* Copying something onto itself, or into itself, would destroy it */
	if (!vfs_path_resolve(vfs_getcwd(), src, rsrc, sizeof(rsrc)) ||
	    !vfs_path_resolve(vfs_getcwd(), dst, rdst, sizeof(rdst)))
		return -ENAMETOOLONG;
	len = strlen(rsrc);
	if (!strcmp(rsrc, rdst) ||
	    (dent.type == FS_DT_DIR && !strncmp(rsrc, rdst, len) &&
	     rdst[len] == '/')) {
		cmd_err("Cannot copy '%s' to '%s'\n", src, dst);
		return -EINVAL;
	}

	if (dent.type != FS_DT_DIR)
		return cp_file(src, dst, totalp);
	if (!recursive) {
		cmd_err("Cannot copy directory '%s' without -r\n", src);
		return -EISDIR;
	}

	ret = vfs_mkdir(dst);
	if (ret && ret != -EEXIST) {
		cmd_err("Cannot create '%s': %dE\n", dst, ret);
		return ret;
	}
	ret = ls_read_dir(src, &ents);
	if (ret) {
		cmd_err("Cannot read '%s': %dE\n", src, ret);
		return ret;
	}
	alist_for_each(ent, &ents) {
		char *from = vfs_join(src, ent->name);
		char *to = vfs_join(dst, ent->name);

		ret = from && to ? cp_path(from, to, true, totalp) : -ENOMEM;
		free(from);
		free(to);
		if (ret)
			break;
	}
	alist_uninit(&ents);

	return ret;
}

int do_cp(struct getopt_state *gs)
{
	struct fs_dirent dent;
	bool recursive = false;
	const char *dst;
	int opt, ret, count;
	long total = 0;
	bool into;

	while ((opt = getopt(gs, "+r")) > 0) {
		switch (opt) {
		case 'r':
			recursive = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}
	count = gs->argc - gs->index;
	if (count < 2)
		return CMD_RET_USAGE;
	ret = vfs_init();
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	/* With several sources, or a directory to copy into, use its name */
	dst = gs->argv[gs->argc - 1];
	into = !vfs_stat(dst, &dent) && dent.type == FS_DT_DIR;
	if (count > 2 && !into)
		return cmd_fail(-ENOTDIR, "Cannot copy into '%s': %dE\n", dst,
				-ENOTDIR);

	for (; gs->index < gs->argc - 1; gs->index++) {
		const char *src = gs->argv[gs->index];
		const char *leaf = strrchr(src, '/');
		char *to = NULL;

		if (into) {
			to = vfs_join(dst, leaf ? leaf + 1 : src);
			if (!to)
				return cmd_fail(-ENOMEM, "Out of memory\n");
		}
		ret = cp_path(src, to ?: dst, recursive, &total);
		free(to);
		if (ret)
			return cmd_err_note(ret);
	}
	printf("%ld bytes copied\n", total);

	return CMD_RET_SUCCESS;
}

/**
 * cmp_open() - Open a file to compare
 *
 * @path: VFS path of the file
 * @filp: Returns the open file
 * @sizep: Returns the size of the file
 * Return: 0 if OK, -ve on error
 */
static int cmp_open(const char *path, struct udevice **filp, loff_t *sizep)
{
	struct file_uc_priv *uc_priv;
	int ret;

	ret = vfs_open_file(path, DIR_O_RDONLY, filp);
	if (ret) {
		cmd_err("Cannot open '%s': %dE\n", path, ret);
		return ret;
	}
	uc_priv = dev_get_uclass_priv(*filp);
	*sizep = uc_priv->size;

	return 0;
}

int do_vfs_cmp(struct getopt_state *gs)
{
	char buf1[COPY_BUF_SIZE], buf2[COPY_BUF_SIZE];
	const char *path1, *path2;
	struct udevice *fil1, *fil2;
	loff_t size1, size2, pos;
	int ret, i;

	if (getopt(gs, "+") > 0 || gs->argc - gs->index != 2)
		return CMD_RET_USAGE;
	path1 = gs->argv[gs->index];
	path2 = gs->argv[gs->index + 1];
	ret = vfs_init();
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	ret = cmp_open(path1, &fil1, &size1);
	if (ret)
		return cmd_err_note(ret);
	ret = cmp_open(path2, &fil2, &size2);
	if (ret) {
		file_close(fil1);
		return cmd_err_note(ret);
	}

	/* Find the first byte which differs, within the shorter file */
	ret = 0;
	for (pos = 0; !ret && pos < min(size1, size2); ) {
		long len = min((loff_t)COPY_BUF_SIZE, min(size1, size2) - pos);
		long len1, len2;

		len1 = file_read_at(fil1, buf1, pos, len);
		len2 = file_read_at(fil2, buf2, pos, len);
		if (len1 < 0 || len2 < 0 || len1 != len2 || !len1) {
			ret = len1 < 0 ? len1 : len2 < 0 ? len2 : -EIO;
			cmd_err("Cannot read: %dE\n", ret);
			break;
		}
		for (i = 0; i < len1 && buf1[i] == buf2[i]; i++)
			;
		if (i < len1) {
			printf("'%s' and '%s' differ at offset 0x%llx\n", path1,
			       path2, pos + i);
			ret = 1;
		}
		pos += len1;
	}
	if (!ret && size1 != size2) {
		printf("'%s' and '%s' differ in size\n", path1, path2);
		ret = 1;
	}
	file_close(fil1);
	file_close(fil2);
	if (ret < 0)
		return cmd_err_note(ret);

	return ret ? CMD_RET_FAILURE : CMD_RET_SUCCESS;
}

static int do_vfs_rm(struct getopt_state *gs)
{
	bool recursive = false, force = false;
	int ret = CMD_RET_SUCCESS;
	const char *path;
	int opt;

	while ((opt = getopt(gs, "+rf")) > 0) {
		switch (opt) {
		case 'r':
			recursive = true;
			break;
		case 'f':
			force = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}
	if (gs->index == gs->argc)
		return CMD_RET_USAGE;

	/* Carry on after an error, as with the other paths */
	while ((path = getopt_pop(gs))) {
		int err;

		if (recursive)
			err = vfs_unlink_recursive(path);
		else
			err = vfs_unlink(path);
		if (err == -ENOENT && force)
			continue;
		if (err) {
			printf("Cannot remove '%s': %dE\n", path, err);
			ret = CMD_RET_FAILURE;
		}
	}

	return ret;
}

U_BOOT_CMD_GETOPT_COMPLETE(
	rm,	CONFIG_SYS_MAXARGS,	0,	do_vfs_rm,
	"delete files",
	"[-rf] <path>...\n"
	"    - Delete each file at 'path' in the VFS\n"
	"      -r  Delete a directory too, along with all it contains\n"
	"      -f  Do not complain if a path does not exist",
	vfs_cmd_complete
);

static int do_vfs_mv(struct cmd_tbl *cmdtp, int flag, int argc,
		     char *const argv[])
{
	int ret;

	if (argc < 3)
		return CMD_RET_USAGE;

	ret = vfs_rename(argv[1], argv[2]);
	if (ret) {
		printf("Error: %dE\n", ret);
		return CMD_RET_FAILURE;
	}

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_COMPLETE(
	mv,	3,	0,	do_vfs_mv,
	"rename/move a file or directory",
	"<old_path> <new_path>\n"
	"    - Rename or move a file/directory within the same filesystem",
	vfs_cmd_complete
);

static int do_vfs_mkdir(struct getopt_state *gs)
{
	int ret = CMD_RET_SUCCESS;
	bool parents = false;
	const char *path;
	int opt;

	while ((opt = getopt(gs, "+p")) > 0) {
		switch (opt) {
		case 'p':
			parents = true;
			break;
		default:
			return CMD_RET_USAGE;
		}
	}
	if (gs->index == gs->argc)
		return CMD_RET_USAGE;

	/* Carry on after an error, as with the other paths */
	while ((path = getopt_pop(gs))) {
		int err;

		if (parents)
			err = vfs_mkdir_parents(path);
		else
			err = vfs_mkdir(path);
		if (err) {
			printf("Cannot create '%s': %dE\n", path, err);
			ret = CMD_RET_FAILURE;
		}
	}

	return ret;
}

U_BOOT_CMD_GETOPT_COMPLETE(
	mkdir,	CONFIG_SYS_MAXARGS,	0,	do_vfs_mkdir,
	"create directories",
	"[-p] <path>...\n"
	"    - Create a directory at each 'path' in the VFS\n"
	"      -p  Create any missing parent directories and do not complain\n"
	"          if the directory exists",
	vfs_cmd_complete
);

static int do_rmdir(struct getopt_state *gs)
{
	int ret = CMD_RET_SUCCESS;
	const char *path;

	if (gs->index == gs->argc)
		return CMD_RET_USAGE;

	/* Carry on after an error, as with the other directories */
	while ((path = getopt_pop(gs))) {
		int err = vfs_rmdir(path);

		if (err) {
			printf("Cannot remove '%s': %dE\n", path, err);
			ret = CMD_RET_FAILURE;
		}
	}

	return ret;
}

U_BOOT_CMD_NOOPTS_COMPLETE(
	rmdir,	CONFIG_SYS_MAXARGS,	0,	do_rmdir,
	"remove empty directories",
	"<path>...\n"
	"    - Remove each directory at 'path' in the VFS, if it is empty",
	vfs_cmd_complete
);

static int do_vfs_ln(struct cmd_tbl *cmdtp, int flag, int argc,
		     char *const argv[])
{
	int ret;

	if (argc < 3)
		return CMD_RET_USAGE;

	ret = vfs_ln(argv[2], argv[1]);
	if (ret) {
		printf("Error: %dE\n", ret);
		return CMD_RET_FAILURE;
	}

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_COMPLETE(
	ln,	3,	0,	do_vfs_ln,
	"create a symbolic link",
	"<target> <linkname>\n"
	"    - Create symlink 'linkname' pointing to 'target'",
	vfs_cmd_complete
);

/**
 * show_or_set() - Show a string, or set an environment variable to it
 *
 * @var: Name of the variable to set, or NULL to print @str
 * @str: String to use
 * Return: CMD_RET_... value
 */
static int show_or_set(const char *var, const char *str)
{
	int ret;

	if (!var) {
		printf("%s\n", str);
		return CMD_RET_SUCCESS;
	}
	ret = env_set(var, str);
	if (ret)
		return cmd_fail(ret, "Cannot set '%s': %dE\n", var, ret);

	return CMD_RET_SUCCESS;
}

static int do_readlink(struct getopt_state *gs)
{
	char target[FILE_MAX_PATH_LEN];
	const char *path;
	int ret;

	if (getopt(gs, "+") > 0)
		return CMD_RET_USAGE;
	path = getopt_pop(gs);
	if (!path)
		return CMD_RET_USAGE;
	ret = vfs_init();
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	ret = vfs_readlink(path, target, sizeof(target));
	if (ret < 0)
		return cmd_fail(ret, "Cannot read link '%s': %dE\n", path, ret);

	return show_or_set(getopt_pop(gs), target);
}

U_BOOT_CMD_GETOPT_COMPLETE(
	readlink,	3,	1,	do_readlink,
	"show the target of a symbolic link",
	"<path> [<var>]\n"
	"    - Show the target of the link at 'path', or put it in 'var'",
	vfs_cmd_complete
);

/**
 * path_split() - Find the last component of a path
 *
 * Trailing '/' characters are ignored, as with the shell commands, so the
 * last component of "/a/b/" is "b". The root "/" is its own last component.
 *
 * @path: Path to split, which is updated to drop any trailing '/'
 * @basep: Returns the last component, within @path
 * Return: length of the directory part, which is 0 if there is none
 */
static int path_split(char *path, char **basep)
{
	char *slash;
	int len;

	len = strlen(path);
	while (len > 1 && path[len - 1] == '/')
		path[--len] = '\0';
	slash = strrchr(path, '/');
	if (!slash || !slash[1]) {
		*basep = path;
		return 0;
	}
	*basep = slash + 1;

	return slash - path;
}

static int do_basename(struct getopt_state *gs)
{
	char path[FILE_MAX_PATH_LEN], *base;
	const char *arg;

	if (getopt(gs, "+") > 0)
		return CMD_RET_USAGE;
	arg = getopt_pop(gs);
	if (!arg)
		return CMD_RET_USAGE;
	strlcpy(path, arg, sizeof(path));
	path_split(path, &base);

	return show_or_set(getopt_pop(gs), base);
}

U_BOOT_CMD_GETOPT(
	basename,	3,	1,	do_basename,
	"show the last component of a path",
	"<path> [<var>]\n"
	"    - Show 'path' without its directory, or put that in 'var'"
);

static int do_dirname(struct getopt_state *gs)
{
	char path[FILE_MAX_PATH_LEN], *base;
	const char *arg;
	int len;

	if (getopt(gs, "+") > 0)
		return CMD_RET_USAGE;
	arg = getopt_pop(gs);
	if (!arg)
		return CMD_RET_USAGE;
	strlcpy(path, arg, sizeof(path));
	len = path_split(path, &base);

	/* With no directory, the path is relative to the current one */
	if (base == path && *path != '/') {
		strcpy(path, ".");
	} else {
		while (len > 1 && path[len - 1] == '/')
			len--;
		path[len ?: 1] = '\0';
	}

	return show_or_set(getopt_pop(gs), path);
}

U_BOOT_CMD_GETOPT(
	dirname,	3,	1,	do_dirname,
	"show the directory part of a path",
	"<path> [<var>]\n"
	"    - Show 'path' without its last component, or put that in 'var'"
);

static int do_tree_recurse(const char *path, int depth, int max_depth)
{
	struct udevice *mnt_dev, *dir;
	struct fs_dir_stream *strm;
	const char *subpath;
	struct fs_dirent dent;
	int ret;

	if (max_depth && depth >= max_depth)
		return 0;

	{
		struct udevice *vfs;

		vfs = vfs_root();
		if (!vfs)
			return -ENXIO;
		ret = vfs_find_mount(vfs, path, &mnt_dev, &subpath);
	}
	if (ret)
		return ret;

	ret = fs_lookup_dir(vfs_mount_target(mnt_dev), subpath, &dir);
	if (ret)
		return ret;

	ret = dir_open(dir, &strm);
	if (ret)
		return ret;

	while (!dir_read(dir, strm, &dent)) {
		if (!strcmp(dent.name, ".") || !strcmp(dent.name, ".."))
			continue;

		printf("%*s%s%s\n", depth * 4, "", dent.name,
		       dent.type == FS_DT_DIR ? "/" :
		       dent.type == FS_DT_LNK ? "@" : "");

		if (dent.type == FS_DT_DIR) {
			char child_path[FILE_MAX_PATH_LEN];

			if (path[strlen(path) - 1] == '/')
				snprintf(child_path, sizeof(child_path),
					 "%s%s", path, dent.name);
			else
				snprintf(child_path, sizeof(child_path),
					 "%s/%s", path, dent.name);
			do_tree_recurse(child_path, depth + 1, max_depth);
		}
	}

	dir_close(dir, strm);

	return 0;
}

static int do_tree(struct getopt_state *gs)
{
	const char *path = getopt_pop(gs);
	char resolved[FILE_MAX_PATH_LEN];
	int ret;

	ret = vfs_init();
	if (ret)
		return CMD_RET_FAILURE;

	path = path ? path : vfs_getcwd();
	if (path[0] != '/') {
		const char *cwd = vfs_getcwd();
		int cwd_len = strlen(cwd);

		if (cwd_len == 1)
			snprintf(resolved, sizeof(resolved), "/%s", path);
		else
			snprintf(resolved, sizeof(resolved), "%s/%s", cwd,
				 path);
		path = resolved;
	}

	printf("%s\n", path);
	ret = do_tree_recurse(path, 1, 3);
	if (ret)
		return cmd_fail(ret, "tree failed: %dE\n", ret);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS_COMPLETE(
	tree,	2,	1,	do_tree,
	"list directory tree",
	"[<path>]\n"
	"    - Recursively list directory tree (max 3 levels deep)",
	vfs_cmd_complete
);

static void print_size_human(u64 bytes)
{
	if (bytes >= (u64)1024 * 1024 * 1024)
		printf("%llu.%llu GiB", bytes >> 30,
		       (bytes & ((1 << 30) - 1)) / (((u64)1 << 30) / 10));
	else if (bytes >= 1024 * 1024)
		printf("%llu.%llu MiB", bytes >> 20,
		       (bytes & ((1 << 20) - 1)) / ((1 << 20) / 10));
	else if (bytes >= 1024)
		printf("%llu KiB", bytes >> 10);
	else
		printf("%llu B", bytes);
}

static void print_df_one(const char *name, struct fs_statfs *stats)
{
	u64 used = stats->blocks - stats->bfree;
	u64 total_bytes = stats->blocks * stats->bsize;
	u64 free_bytes = stats->bfree * stats->bsize;
	u64 used_bytes = used * stats->bsize;

	printf("%-16s %6lu %10llu %10llu %10llu  ", name, stats->bsize,
	       total_bytes, used_bytes, free_bytes);
	print_size_human(total_bytes);
	printf("\n");
}

static int do_df(struct getopt_state *gs)
{
	struct fs_statfs stats;
	const char *path;
	int ret;

	path = getopt_pop(gs);
	if (path) {
		/* Single filesystem */
		ret = vfs_statfs(path, &stats);
		if (ret)
			return cmd_fail(ret, "Error: %dE\n", ret);
		printf("%-16s %6s %10s %10s %10s  %s\n",
		       "Filesystem", "Blksz", "Total", "Used", "Free",
		       "Size");
		print_df_one(path, &stats);
	} else {
		/* All mounts */
		ret = vfs_init();
		if (ret)
			return CMD_RET_FAILURE;

		printf("%-16s %6s %10s %10s %10s  %s\n",
		       "Filesystem", "Blksz", "Total", "Used", "Free",
		       "Size");
		vfs_print_df();
	}

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS(
	df,	2,	1,	do_df,
	"show filesystem usage",
	"[<path>]\n"
	"    - Show usage for the filesystem at 'path', or all mounts"
);

static const char *fs_type_name(unsigned int type)
{
	switch (type) {
	case FS_DT_DIR:
		return "directory";
	case FS_DT_REG:
		return "regular file";
	case FS_DT_LNK:
		return "symbolic link";
	default:
		return "unknown";
	}
}

static int do_stat(struct getopt_state *gs)
{
	struct fs_dirent dent;
	const char *path;
	int ret;

	path = getopt_pop(gs);
	if (!path)
		return CMD_RET_USAGE;

	ret = vfs_stat(path, &dent);
	if (ret)
		return cmd_fail(ret, "Error: %dE\n", ret);

	printf("  File: %s\n", dent.name);
	printf("  Size: %llu\n", dent.size);
	printf("  Type: %s\n", fs_type_name(dent.type));
	if (dent.type == FS_DT_LNK) {
		char target[FILE_MAX_PATH_LEN];
		int len;

		len = vfs_readlink(path, target, sizeof(target));
		if (len >= 0)
			printf("  Link: %s\n", target);
	}
	if (dent.change_time.tm_year) {
		printf("Modify: %04d-%02d-%02d %02d:%02d:%02d\n",
		       dent.change_time.tm_year, dent.change_time.tm_mon,
		       dent.change_time.tm_mday, dent.change_time.tm_hour,
		       dent.change_time.tm_min, dent.change_time.tm_sec);
	}
	if (dent.access_time.tm_year) {
		printf("Access: %04d-%02d-%02d %02d:%02d:%02d\n",
		       dent.access_time.tm_year, dent.access_time.tm_mon,
		       dent.access_time.tm_mday, dent.access_time.tm_hour,
		       dent.access_time.tm_min, dent.access_time.tm_sec);
	}
	if (dent.create_time.tm_year) {
		printf(" Birth: %04d-%02d-%02d %02d:%02d:%02d\n",
		       dent.create_time.tm_year, dent.create_time.tm_mon,
		       dent.create_time.tm_mday, dent.create_time.tm_hour,
		       dent.create_time.tm_min, dent.create_time.tm_sec);
	}

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_NOOPTS_COMPLETE(
	stat,	2,	1,	do_stat,
	"display file status",
	"<path>\n"
	"    - Show type, size and timestamps of a file or directory",
	vfs_cmd_complete
);

static int do_vfs_size(struct cmd_tbl *cmdtp, int flag, int argc,
		       char *const argv[])
{
	struct fs_dirent dent;
	int ret;

	if (is_legacy_form(argc, argv))
		return do_size(argc, argv, FS_TYPE_ANY);
	if (argc != 2)
		return CMD_RET_USAGE;

	ret = vfs_stat(argv[1], &dent);
	if (ret) {
		printf("Error: %dE\n", ret);
		return CMD_RET_FAILURE;
	}

	env_set_hex("filesize", dent.size);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_COMPLETE(
	size,	4,	0,	do_vfs_size,
	"determine a file's size",
	"<path>\n"
	"    - Find file at 'path' in the VFS, determine its size,\n"
	"      and store in the 'filesize' variable.\n"
	"size <interface> <dev[:part]> <filename>\n"
	"    - Legacy: find the size of a file on a block device",
	vfs_cmd_complete
);

static int do_vfs_load(struct cmd_tbl *cmdtp, int flag, int argc,
		       char *const argv[])
{
	struct file_uc_priv *uc_priv;
	ulong addr, bytes = 0;
	struct udevice *fil;
	long len_read;
	loff_t pos = 0;
	void *buf;
	int ret;

	if (argc < 3)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], NULL);
	if (argc >= 4)
		bytes = hextoul(argv[3], NULL);
	if (argc >= 5)
		pos = hextoull(argv[4], NULL);

	ret = vfs_open_file(argv[2], DIR_O_RDONLY, &fil);
	if (ret) {
		printf("Error: %dE\n", ret);
		return CMD_RET_FAILURE;
	}

	uc_priv = dev_get_uclass_priv(fil);
	if (!bytes)
		bytes = uc_priv->size - pos;

	buf = map_sysmem(addr, bytes);
	len_read = file_read_at(fil, buf, pos, bytes);
	unmap_sysmem(buf);
	file_close(fil);

	if (len_read < 0) {
		printf("Read failed: %ldE\n", len_read);
		return CMD_RET_FAILURE;
	}

	env_set_hex("fileaddr", addr);
	env_set_hex("filesize", len_read);

	printf("%ld bytes read\n", len_read);

	return CMD_RET_SUCCESS;
}

static int do_load_vfs(struct cmd_tbl *cmdtp, int flag, int argc,
		       char *const argv[])
{
	char *endp;

	/*
	 * Detect legacy syntax: load <interface> [<dev[:part]> ...]
	 * If argv[1] is not a pure hex number, assume legacy syntax.
	 */
	if (argc >= 2) {
		hextoul(argv[1], &endp);
		if (*endp)
			return do_load(argc, argv, FS_TYPE_ANY);
	}

	return do_vfs_load(cmdtp, flag, argc, argv);
}

static int do_fstypes(struct getopt_state *gs)
{
	return do_fs_types();
}

U_BOOT_CMD_NOOPTS(
	fstypes, 1, 1, do_fstypes,
	"List supported filesystem types", ""
);

U_BOOT_CMD(
	fstype, 4, 1, do_fs_type,
	"Look up a filesystem type",
	"<interface> <dev>:<part>\n"
	"- print filesystem type\n"
	"fstype <interface> <dev>:<part> <varname>\n"
	"- set environment variable to filesystem type\n"
);

U_BOOT_CMD_COMPLETE(
	load,	7,	0,	do_load_vfs,
	"load binary file from a filesystem",
	"<addr> <path> [bytes [pos]]\n"
	"    - Load binary file from 'path' in the VFS to address 'addr'.\n"
	"      'bytes' gives the size to load in bytes.\n"
	"      If 'bytes' is 0 or omitted, the file is read until the end.\n"
	"      'pos' gives the file byte position to start reading from.\n"
	"      If 'pos' is 0 or omitted, the file is read from the start.\n"
	"load <interface> [<dev[:part]> [<addr> [<filename> [bytes [pos]]]]]\n"
	"    - Legacy: load from block device interface",
	vfs_cmd_complete
);

static int do_vfs_save(struct cmd_tbl *cmdtp, int flag, int argc,
		       char *const argv[])
{
	struct udevice *fil;
	long bytes, written;
	unsigned long addr;
	loff_t pos = 0;
	void *buf;
	int ret;

	if (is_legacy_form(argc, argv))
		return do_save(argc, argv, FS_TYPE_ANY);
	if (argc < 4 || argc > 5)
		return CMD_RET_USAGE;

	addr = hextoul(argv[1], NULL);
	bytes = hextoul(argv[3], NULL);
	if (argc >= 5)
		pos = hextoul(argv[4], NULL);

	ret = vfs_open_file(argv[2], DIR_O_WRONLY, &fil);
	if (ret) {
		printf("Error: %dE\n", ret);
		return CMD_RET_FAILURE;
	}

	buf = map_sysmem(addr, bytes);
	written = file_write_at(fil, buf, pos, bytes);
	unmap_sysmem(buf);
	file_close(fil);

	if (written < 0) {
		printf("Error: %ldE\n", written);
		return CMD_RET_FAILURE;
	}

	printf("%ld bytes written\n", written);

	return CMD_RET_SUCCESS;
}

U_BOOT_CMD_COMPLETE(
	save,	7,	0,	do_vfs_save,
	"save memory to a file",
	"<addr> <path> <bytes> [pos]\n"
	"    - Save 'bytes' from address 'addr' to 'path' in the VFS.\n"
	"      'pos' gives the file byte position to start writing to.\n"
	"      If 'pos' is 0 or omitted, the file is written from the start.\n"
	"save <interface> <dev[:part]> <addr> <filename> <bytes> [pos]\n"
	"    - Legacy: save to a block device",
	vfs_cmd_complete
);
