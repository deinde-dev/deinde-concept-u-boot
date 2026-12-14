// SPDX-License-Identifier: GPL-2.0
/*
 * More VFS commands - cp and cmp on files, readlink, basename, dirname, tree,
 * df and stat
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#include <alist.h>
#include <command.h>
#include <dm.h>
#include <env.h>
#include <file.h>
#include <fs.h>
#include <fs_legacy.h>
#include <getopt.h>
#include <malloc.h>
#include <vfs.h>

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
	case FS_DT_BLK:
		return "block device";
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
