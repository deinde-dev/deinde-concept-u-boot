// SPDX-License-Identifier: GPL-2.0
/*
 * Virtual Filesystem layer
 *
 * Manages a mount tree using UCLASS_MOUNT devices as children of
 * UCLASS_DIR devices, providing unified path resolution across mounted
 * filesystems. Inspired by the Linux VFS.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_MOUNT

#include <alist.h>
#include <blk.h>
#include <command.h>
#include <ctype.h>
#include <dir.h>
#include <dm.h>
#include <env.h>
#include <event.h>
#include <file.h>
#include <fs.h>
#include <fs_common.h>
#include <fs_legacy.h>
#include <malloc.h>
#include <part.h>
#include <vfs.h>
#include "vfs_internal.h"
#include <dm/device-internal.h>
#include <dm/lists.h>
#include <dm/root.h>
#include <dm/uclass-internal.h>

#define vfs_foreach_mount(mnt, pos) \
	for (uclass_first_device(UCLASS_MOUNT, &(pos)); \
	     (pos) && ((mnt) = dev_get_uclass_priv(pos)); \
	     uclass_next_device(&(pos)))

/**
 * canonicalise_path() - Remove . and .. components from an absolute path
 *
 * Modifies @buf in place. The path must start with '/'.
 *
 * @buf: Absolute path to canonicalise (modified in place)
 */
static int canonicalise_path(char *buf)
{
	char *p, *token;
	char *stack[64];
	int depth = 0;

	/* Tokenise by '/' and resolve . and .. */
	p = buf + 1;	/* skip leading '/' */
	while (*p) {
		token = p;
		while (*p && *p != '/')
			p++;
		if (*p)
			*p++ = '\0';

		if (!*token || !strcmp(token, ".")) {
			continue;
		} else if (!strcmp(token, "..")) {
			if (depth > 0)
				depth--;
		} else {
			if (depth >= ARRAY_SIZE(stack))
				return -ENAMETOOLONG;
			stack[depth++] = token;
		}
	}

	/*
	 * Rebuild the path from the stack. This always fits in buf since
	 * removing . and .. components can only shorten the path. Each
	 * component is moved towards the start of buf, perhaps overlapping
	 * where it was, so use memmove()
	 */
	p = buf;
	*p++ = '/';
	for (int i = 0; i < depth; i++) {
		int len = strlen(stack[i]);

		if (i > 0)
			*p++ = '/';
		memmove(p, stack[i], len);
		p += len;
	}
	*p = '\0';

	/* Ensure root is "/" not "" */
	if (!buf[1])
		buf[0] = '/';

	return 0;
}

const char *vfs_path_resolve(const char *cwd, const char *path, char *buf,
			     int size)
{
	if (!path || !*path) {
		strncpy(buf, cwd, size);
		buf[size - 1] = '\0';
		return buf;
	}

	if (*path == '/') {
		strncpy(buf, path, size);
		buf[size - 1] = '\0';
	} else {
		int len = strlen(cwd);

		if (len == 1)
			snprintf(buf, size, "/%s", path);
		else
			snprintf(buf, size, "%s/%s", cwd, path);
	}

	if (canonicalise_path(buf))
		return NULL;

	return buf;
}

const char *vfs_getcwd(void)
{
	struct udevice *vfs = vfs_root();
	struct vfs_priv *priv;

	if (!vfs)
		return "/";
	priv = dev_get_priv(vfs);

	return priv->cwd;
}

int vfs_chdir(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct udevice *vfs, *mnt;
	const char *subpath, *abs;
	struct vfs_priv *priv;
	int len, ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("vci", -ENXIO);
	priv = dev_get_priv(vfs);

	abs = vfs_path_resolve(vfs_getcwd(), path, resolved, sizeof(resolved));
	if (!abs)
		return log_msg_ret("vcp", -ENAMETOOLONG);

	/* Verify the path exists by trying to resolve it */
	if (strcmp(abs, "/")) {
		struct fs_dirent dent;

		ret = vfs_find_mount(vfs, abs, &mnt, &subpath);
		if (ret)
			return log_msg_ret("vcf", ret);

		/*
		 * Check the directory itself, since the mount only shows which
		 * filesystem holds it. A symbolic link may point to a
		 * directory, so allow one here and let the filesystem follow it
		 */
		ret = vfs_stat(abs, &dent);
		if (ret)
			return log_msg_ret("vcs", ret);
		if (dent.type != FS_DT_DIR && dent.type != FS_DT_LNK)
			return log_msg_ret("vcr", -ENOTDIR);
	}

	len = strlen(abs);

	/* Strip trailing slash (but keep "/" for root) */
	if (len > 1 && abs[len - 1] == '/')
		len--;

	if (len >= sizeof(priv->cwd))
		return log_msg_ret("vcl", -ENAMETOOLONG);

	memcpy(priv->cwd, abs, len);
	priv->cwd[len] = '\0';

	return 0;
}

/**
 * find_mount() - Check whether a directory is a mount point
 *
 * @dir: UCLASS_DIR device to check
 * @mntp: Returns the UCLASS_MOUNT device if found
 * Return: 0 if found, -ENOENT if not
 */
static int find_mount(struct udevice *dir, struct udevice **mntp)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	vfs_foreach_mount(mnt, dev) {
		if (mnt->dir == dir) {
			*mntp = dev;
			return 0;
		}
	}

	return -ENOENT;
}

/**
 * find_mount_by_target() - Find the mount for a given FS device
 *
 * @fsdev: UCLASS_FS device to search for
 * @mntp: Returns the UCLASS_MOUNT device if found
 * Return: 0 if found, -ENOENT if not
 */
static int find_mount_by_target(struct udevice *fsdev, struct udevice **mntp)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	vfs_foreach_mount(mnt, dev) {
		if (mnt->target == fsdev) {
			*mntp = dev;
			return 0;
		}
	}

	return -ENOENT;
}

/**
 * find_mount_at() - Find a mount on a directory of a filesystem
 *
 * @fs: Filesystem device which holds the directory
 * @path: Path of the directory within @fs, which need not be nul-terminated
 * @len: Length of @path
 * @below: false to look for a mount on the directory itself, true to look for
 *	one on a directory within it
 * Return: UCLASS_MOUNT device, or NULL if there is none
 */
static struct udevice *find_mount_at(struct udevice *fs, const char *path,
				     int len, bool below)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	vfs_foreach_mount(mnt, dev) {
		struct dir_uc_priv *uc_priv;

		if (dev_get_parent(mnt->dir) != fs)
			continue;
		uc_priv = dev_get_uclass_priv(mnt->dir);
		if (strncmp(uc_priv->path, path, len))
			continue;
		if (below ? uc_priv->path[len] == '/' : !uc_priv->path[len])
			return dev;
	}

	return NULL;
}

/**
 * walk_path() - Walk a path following mount points
 *
 * Goes through the path a component at a time, crossing into the mounted
 * filesystem at each mount point. This uses the list of mounts rather than
 * looking up directories, so nothing is created along the way. It stops
 * when no mount point remains further along the path.
 *
 * @path: Path to walk (without leading '/')
 * @start: Starting FS device
 * @mntp: Returns the deepest mount found, or NULL if none
 * @remainp: Returns pointer to the rest of the path, within the filesystem
 *	which is returned
 * Return: The FS after the deepest mount crossed (same as @start if none)
 */
static struct udevice *walk_path(const char *path, struct udevice *start,
				 struct udevice **mntp, const char **remainp)
{
	struct udevice *best = NULL, *cur_fs = start;
	const char *fs_path = path;
	const char *p = path;

	while (*p) {
		struct udevice *mnt_dev;
		struct vfsmount *mnt;
		const char *end;

		p += strspn(p, "/");
		if (!*p)
			break;
		end = strchrnul(p, '/');

		mnt_dev = find_mount_at(cur_fs, fs_path, end - fs_path, false);
		if (!mnt_dev) {
			/* keep going if something is mounted further along */
			if (!find_mount_at(cur_fs, fs_path, end - fs_path, true))
				break;
			p = end;
			continue;
		}

		/* Found a mount - record it and cross into the FS */
		best = mnt_dev;
		p = end + strspn(end, "/");
		fs_path = p;
		mnt = dev_get_uclass_priv(mnt_dev);
		cur_fs = mnt->target;
	}

	*mntp = best;
	*remainp = fs_path;

	return cur_fs;
}

int vfs_mount_path(struct udevice *mnt_dev, char *buf, int size)
{
	struct vfsmount *mnt = dev_get_uclass_priv(mnt_dev);
	struct dir_uc_priv *uc_priv = dev_get_uclass_priv(mnt->dir);
	struct udevice *parent_fs = dev_get_parent(mnt->dir);

	if (parent_fs == vfs_root()) {
		snprintf(buf, size, "/%s", uc_priv->path);
	} else {
		char parent_path[FILE_MAX_PATH_LEN];
		struct udevice *pdev;
		int ret;

		ret = find_mount_by_target(parent_fs, &pdev);
		if (ret)
			return ret;

		ret = vfs_mount_path(pdev, parent_path, sizeof(parent_path));
		if (ret)
			return ret;
		snprintf(buf, size, "%s/%s", parent_path, uc_priv->path);
	}

	return 0;
}

/*
 * VFS root filesystem - this holds a ramfs, so that files and directories can
 * be created in the root, as well as the directories which other filesystems
 * are mounted on
 */

static int vfs_rootfs_probe(struct udevice *dev)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	ramfs_init(&priv->rfs);
	if (IS_ENABLED(CONFIG_VFS_AUTOMOUNT))
		alist_init_struct(&priv->automounts, struct vfs_automount);

	return 0;
}

/**
 * automount_free() - Free the strings held by an automount
 *
 * @am: Automount to free
 */
static void automount_free(struct vfs_automount *am)
{
	free(am->path);
	free(am->cmd);
}

static int vfs_rootfs_remove(struct udevice *dev)
{
	struct vfs_priv *priv = dev_get_priv(dev);
	struct vfs_automount *am;

	if (IS_ENABLED(CONFIG_VFS_AUTOMOUNT)) {
		alist_for_each(am, &priv->automounts)
			automount_free(am);
		alist_uninit(&priv->automounts);
	}
	ramfs_free(&priv->rfs);

	return 0;
}

static int vfs_rootfs_mount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);
	struct vfs_priv *priv = dev_get_priv(dev);

	if (uc_priv->mounted)
		return log_msg_ret("rfm", -EISCONN);

	strcpy(priv->cwd, "/");

	uc_priv->mounted = true;

	return 0;
}

static int vfs_rootfs_unmount(struct udevice *dev)
{
	return log_msg_ret("rfu", -EBUSY);
}

static int vfs_rootfs_lookup_dir(struct udevice *dev, const char *path,
				 struct udevice **dirp)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_lookup_dir(dev, &priv->rfs, path, dirp);
}

static int vfs_rootfs_mkdir(struct udevice *dev, const char *path)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_mkdir(&priv->rfs, path);
}

static int vfs_rootfs_rmdir(struct udevice *dev, const char *path)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_rmdir(&priv->rfs, path);
}

static int vfs_rootfs_unlink(struct udevice *dev, const char *path)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_unlink(&priv->rfs, path);
}

static int vfs_rootfs_rename(struct udevice *dev, const char *old_path,
			     const char *new_path)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_rename(&priv->rfs, old_path, new_path);
}

static int vfs_rootfs_ln(struct udevice *dev, const char *path,
			 const char *target)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_ln(&priv->rfs, path, target);
}

static int vfs_rootfs_readlink(struct udevice *dev, const char *path,
			       char *buf, int size)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_readlink(&priv->rfs, path, buf, size);
}

/* Exported functions */

int vfs_find_mount(struct udevice *vfs, const char *path, struct udevice **mntp,
		   const char **subpathp)
{
	struct udevice *best;
	const char *p;

	p = path;
	if (*p == '/')
		p++;

	/* With no mount on the way, the path is in the VFS root */
	walk_path(p, vfs, &best, subpathp);
	*mntp = best;

	return 0;
}

struct udevice *vfs_mount_target(struct udevice *mnt)
{
	struct vfsmount *mnt_priv;

	if (!mnt)
		return vfs_root();
	mnt_priv = dev_get_uclass_priv(mnt);

	return mnt_priv->target;
}

/**
 * is_mounted_on() - Check whether something is mounted on a directory
 *
 * @vfs: VFS root
 * @path: Absolute path of the directory
 * Return: true if a filesystem is mounted there
 */
static bool is_mounted_on(struct udevice *vfs, const char *path)
{
	struct udevice *mnt;
	const char *subpath;

	return !vfs_find_mount(vfs, path, &mnt, &subpath) && mnt && !*subpath;
}

/**
 * automount_check() - Mount anything which a path needs, by automount
 *
 * Each automount directory which is @path, or which holds it, has its command
 * run if nothing is mounted on it yet. The command is given the directory in
 * the 'automount_path' environment variable.
 *
 * @vfs: VFS root
 * @path: Absolute path, with no '.' or '..' components
 * Return: 0 if OK, -ENODEV if a command fails or mounts nothing, other -ve on
 *	error
 */
static int automount_check(struct udevice *vfs, const char *path)
{
	struct vfs_priv *priv = dev_get_priv(vfs);
	const struct vfs_automount *am;

	if (!IS_ENABLED(CONFIG_VFS_AUTOMOUNT) || priv->automount_busy)
		return 0;
again:
	alist_for_each(am, &priv->automounts) {
		int len = strlen(am->path);
		char *dir, *cmd;
		int ret;

		if (strncmp(path, am->path, len) ||
		    (path[len] && path[len] != '/'))
			continue;
		if (is_mounted_on(vfs, am->path))
			continue;

		/* the command may change the list, so take a copy */
		dir = strdup(am->path);
		cmd = strdup(am->cmd);
		if (!dir || !cmd) {
			free(dir);
			free(cmd);
			return log_msg_ret("acm", -ENOMEM);
		}

		priv->automount_busy = true;
		env_set("automount_path", dir);
		ret = run_command(cmd, 0);
		env_set("automount_path", NULL);
		priv->automount_busy = false;

		if (ret) {
			printf("automount command '%s' failed\n", cmd);
			ret = -ENODEV;
		} else if (!is_mounted_on(vfs, dir)) {
			printf("automount command '%s' did not mount anything\n",
			       cmd);
			ret = -ENODEV;
		}
		free(dir);
		free(cmd);
		if (ret)
			return log_msg_ret("acr", ret);

		/* look again, in case something is mounted within this */
		goto again;
	}

	return 0;
}

int vfs_automount_add(const char *path, const char *cmd)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct vfs_automount new, *am;
	struct fs_dirent dent;
	struct vfs_priv *priv;
	struct udevice *vfs;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("aai", -ENXIO);
	priv = dev_get_priv(vfs);
	path = vfs_path_resolve(vfs_getcwd(), path, resolved, sizeof(resolved));
	if (!path)
		return log_msg_ret("aap", -ENAMETOOLONG);

	/* the directory may have a command already, which may not work */
	priv->automount_busy = true;
	ret = vfs_stat(path, &dent);
	priv->automount_busy = false;
	if (ret)
		return log_msg_ret("aas", ret);
	if (dent.type != FS_DT_DIR)
		return log_msg_ret("aad", -ENOTDIR);

	new.path = strdup(path);
	new.cmd = strdup(cmd);
	if (!new.path || !new.cmd) {
		automount_free(&new);
		return log_msg_ret("aam", -ENOMEM);
	}

	/* a directory has only one command, so replace any it has */
	alist_for_each(am, &priv->automounts) {
		if (!strcmp(path, am->path)) {
			automount_free(am);
			*am = new;
			return 0;
		}
	}
	if (!alist_add(&priv->automounts, new)) {
		automount_free(&new);
		return log_msg_ret("aaa", -ENOMEM);
	}

	return 0;
}

int vfs_automount_remove(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct vfs_automount *from, *to;
	struct vfs_priv *priv;
	struct udevice *vfs;
	bool found = false;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("ari", -ENXIO);
	priv = dev_get_priv(vfs);
	path = vfs_path_resolve(vfs_getcwd(), path, resolved, sizeof(resolved));
	if (!path)
		return log_msg_ret("arp", -ENAMETOOLONG);

	alist_for_each_filter(from, to, &priv->automounts) {
		if (!strcmp(path, from->path)) {
			automount_free(from);
			found = true;
		} else {
			*to++ = *from;
		}
	}
	alist_update_end(&priv->automounts, to);

	return found ? 0 : log_msg_ret("arf", -ENOENT);
}

void vfs_automount_print(void)
{
	const struct vfs_automount *am;
	struct vfs_priv *priv;
	struct udevice *vfs;

	vfs = vfs_root();
	if (!vfs)
		return;
	priv = dev_get_priv(vfs);
	alist_for_each(am, &priv->automounts)
		printf("%-20s %s\n", am->path, am->cmd);
}

/**
 * vfs_resolve_mount() - Resolve a path to its mount and subpath
 *
 * Handles vfs_root lookup, cwd resolution and mount lookup in one call.
 *
 * @path: Absolute or relative VFS path
 * @resolved: Buffer for cwd-resolved path
 * @size: Size of @resolved
 * @mntp: Returns the UCLASS_MOUNT device (NULL for root)
 * @subpathp: Returns the remaining path within the mount
 * Return: 0 if OK, -ve on error
 */
static int vfs_resolve_mount(const char *path, char *resolved, int size,
			     struct udevice **mntp, const char **subpathp)
{
	struct udevice *vfs;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("vrv", -ENXIO);

	path = vfs_path_resolve(vfs_getcwd(), path, resolved, size);
	if (!path)
		return log_msg_ret("vrp", -ENAMETOOLONG);

	ret = automount_check(vfs, path);
	if (ret)
		return log_msg_ret("vra", ret);

	return vfs_find_mount(vfs, path, mntp, subpathp);
}

/**
 * vfs_resolve_dir() - Resolve a path to its parent directory and leaf name
 *
 * Resolves the mount, splits the subpath into directory and leaf, and
 * looks up the directory device.
 *
 * @path: Absolute or relative VFS path
 * @dirp: Returns the UCLASS_DIR device for the parent directory
 * @leafp: Returns allocated copy of the leaf filename (caller must free)
 * Return: 0 if OK, -ve on error
 */
static int vfs_resolve_dir(const char *path, struct udevice **dirp,
			   char **leafp)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath, *dirpart, *leaf;
	struct udevice *mnt;
	char *sub;
	int ret;

	ret = vfs_resolve_mount(path, resolved,
				sizeof(resolved), &mnt, &subpath);
	if (ret)
		return log_msg_ret("vdm", ret);

	/*
	 * Split in place - subpath points into resolved[], so we can
	 * modify it. After the split, dirpart is the directory portion
	 * and leaf points to the leaf filename.
	 */
	sub = (char *)subpath;
	fs_split_path_inplace(sub, &dirpart, &leaf);

	ret = fs_lookup_dir(vfs_mount_target(mnt), dirpart, dirp);
	if (ret)
		return log_msg_ret("vdd", ret);

	*leafp = strdup(leaf);
	if (!*leafp)
		return log_msg_ret("vdl", -ENOMEM);

	return 0;
}

int vfs_resolve(struct udevice *vfs, const char *path, struct udevice **dirp)
{
	char canon[FILE_MAX_PATH_LEN];
	struct udevice *cur_fs, *best;
	const char *remain;
	int ret;

	if (!path || *path != '/')
		return log_msg_ret("vrp", -EINVAL);

	/* Mount points are found by their path, so use a consistent form */
	if (strlcpy(canon, path, sizeof(canon)) >= sizeof(canon) ||
	    canonicalise_path(canon))
		return log_msg_ret("vrc", -ENAMETOOLONG);

	cur_fs = walk_path(canon + 1, vfs, &best, &remain);
	ret = fs_lookup_dir(cur_fs, remain, dirp);

	/* Create a mount point in the VFS root as needed */
	if (ret == -ENOENT && cur_fs == vfs && *remain) {
		ret = fs_do_mkdir(vfs, remain);
		if (!ret)
			ret = fs_lookup_dir(vfs, remain, dirp);
	}
	if (ret)
		return log_msg_ret("vrl", ret);

	return 0;
}

int vfs_mount(struct udevice *vfs, struct udevice *dir, struct udevice *fsdev)
{
	int ret;

	ret = fs_mount(fsdev);
	if (ret && ret != -EISCONN)
		return log_msg_ret("vmm", ret);

	ret = fs_mount_init(vfs, dir, fsdev);
	if (ret) {
		fs_unmount(fsdev);
		return log_msg_ret("vmc", ret);
	}

	return 0;
}

int vfs_umount(struct udevice *mnt_dev)
{
	struct vfsmount *mnt = dev_get_uclass_priv(mnt_dev);
	struct udevice *dev, *target;
	bool shared = false, owned;
	struct vfsmount *other;
	int ret;

	vfs_foreach_mount(other, dev) {
		if (dev == mnt_dev)
			continue;

		/* Something is mounted on a directory in this filesystem */
		if (dev_get_parent(other->dir) == mnt->target)
			return log_msg_ret("vub", -EBUSY);

		/* The filesystem is mounted somewhere else as well */
		if (other->target == mnt->target)
			shared = true;
	}

	if (!shared) {
		ret = fs_unmount(mnt->target);
		if (ret && ret != -ENOTCONN)
			return log_msg_ret("vuu", ret);
	}

	/* the mount device holds these, so take them first */
	target = mnt->target;
	owned = mnt->owned;
	ret = fs_mount_uninit(mnt_dev);
	if (ret)
		return log_msg_ret("vud", ret);

	/* Drop a filesystem which was created just for this mount */
	if (owned) {
		ret = device_remove(target, DM_REMOVE_NORMAL);
		if (!ret)
			ret = device_unbind(target);
		if (ret)
			return log_msg_ret("vur", ret);
	}

	return 0;
}

int vfs_umount_path(struct udevice *vfs, const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct udevice *mnt_dev;
	const char *subpath;
	int ret;

	ret = vfs_resolve_mount(path, resolved, sizeof(resolved),
				&mnt_dev, &subpath);
	if (ret)
		return log_msg_ret("vuf", ret);

	/* Make sure the entire path was consumed (exact match) */
	if (!mnt_dev || *subpath)
		return log_msg_ret("vup", -ENOENT);

	return vfs_umount(mnt_dev);
}

bool vfs_is_mount_point(struct udevice *dir)
{
	struct udevice *mnt;

	return !find_mount(dir, &mnt);
}

int vfs_umount_all(void)
{
	struct udevice *dev, *next;
	struct uclass *uc;
	int ret, err = 0;

	ret = uclass_get(UCLASS_MOUNT, &uc);
	if (ret)
		return ret;

	/*
	 * A filesystem with another mounted within it cannot be unmounted
	 * until that one is, so keep going while there is progress
	 */
	do {
		bool progress = false;

		err = 0;
		uclass_foreach_dev_safe(dev, next, uc) {
			struct vfsmount *mnt = dev_get_uclass_priv(dev);
			struct fs_plat *plat;

			if (!device_active(dev))
				continue;

			/* a pseudo filesystem stays, as on Linux */
			plat = dev_get_uclass_plat(mnt->target);
			if (plat->pseudo)
				continue;

			ret = vfs_umount(dev);
			if (ret)
				err = ret;
			else
				progress = true;
		}
		if (!progress)
			break;
	} while (err);

	return err;
}

void vfs_print_mounts(void)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	vfs_foreach_mount(mnt, dev) {
		char path[FILE_MAX_PATH_LEN];

		if (!vfs_mount_path(dev, path, sizeof(path)))
			printf("%-20s %s\n", path, mnt->target->name);
	}
}

int vfs_open_file(const char *path, enum dir_open_flags_t oflags,
		  struct udevice **filp)
{
	struct udevice *dir;
	char *leaf;
	int ret;

	ret = vfs_resolve_dir(path, &dir, &leaf);
	if (ret)
		return log_msg_ret("vof", ret);

	ret = dir_open_file(dir, leaf, oflags, filp);
	free(leaf);
	if (ret)
		return log_msg_ret("voo", ret);

	return 0;
}

/**
 * print_df_entry() - Show the usage of a filesystem
 *
 * @path: Path which the filesystem is mounted on
 * @fsdev: Filesystem device
 */
static void print_df_entry(const char *path, struct udevice *fsdev)
{
	struct fs_statfs stats;

	if (!fs_do_statfs(fsdev, &stats)) {
		u64 used = stats.blocks - stats.bfree;

		printf("%-16s %6lu %10llu %10llu %10llu\n", path, stats.bsize,
		       stats.blocks * stats.bsize, used * stats.bsize,
		       stats.bfree * stats.bsize);
	} else {
		printf("%-16s %6s %10s %10s %10s\n", path, "-", "-", "-", "-");
	}
}

void vfs_print_df(void)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	/* The root holds files too */
	print_df_entry("/", vfs_root());

	vfs_foreach_mount(mnt, dev) {
		char path[FILE_MAX_PATH_LEN];

		if (vfs_mount_path(dev, path, sizeof(path)))
			continue;
		print_df_entry(path, mnt->target);
	}
}

/**
 * vfs_find_fs() - Find the filesystem which holds a path
 *
 * Resolve the path against the current directory, then find the mount which
 * covers it
 *
 * @path: Absolute or relative VFS path
 * @resolved: Buffer for the resolved path, of FILE_MAX_PATH_LEN bytes
 * @fsp: Returns the filesystem device
 * @subpathp: Returns the path within that filesystem, which is in @resolved
 * Return: 0 if OK, -ENXIO if the VFS is not set up, -ENAMETOOLONG if the path
 * is too long, other -ve on error
 */
static int vfs_find_fs(const char *path, char *resolved, struct udevice **fsp,
		       const char **subpathp)
{
	struct udevice *vfs, *mnt;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("vfi", -ENXIO);

	path = vfs_path_resolve(vfs_getcwd(), path, resolved,
				FILE_MAX_PATH_LEN);
	if (!path)
		return log_msg_ret("vfp", -ENAMETOOLONG);

	ret = automount_check(vfs, path);
	if (ret)
		return log_msg_ret("vfa", ret);

	ret = vfs_find_mount(vfs, path, &mnt, subpathp);
	if (ret)
		return log_msg_ret("vfm", ret);
	*fsp = vfs_mount_target(mnt);

	return 0;
}

int vfs_ln(const char *path, const char *target)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *fs;
	int ret;

	ret = vfs_find_fs(path, resolved, &fs, &subpath);
	if (ret)
		return log_msg_ret("vln", ret);

	return fs_do_ln(fs, subpath, target);
}

int vfs_rename(const char *old_path, const char *new_path)
{
	char resolved_old[FILE_MAX_PATH_LEN];
	char resolved_new[FILE_MAX_PATH_LEN];
	struct udevice *mnt_old, *mnt_new;
	const char *sub_old, *sub_new;
	int ret;

	ret = vfs_resolve_mount(old_path, resolved_old,
				sizeof(resolved_old),
				&mnt_old, &sub_old);
	if (ret)
		return log_msg_ret("vro", ret);

	ret = vfs_resolve_mount(new_path, resolved_new,
				sizeof(resolved_new),
				&mnt_new, &sub_new);
	if (ret)
		return log_msg_ret("vrn", ret);

	/* Both paths must be on the same mount */
	if (mnt_old != mnt_new)
		return log_msg_ret("vrx", -EXDEV);

	return fs_do_rename(vfs_mount_target(mnt_old), sub_old, sub_new);
}

int vfs_readlink(const char *path, char *buf, int size)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct udevice *mnt;
	const char *subpath;
	int ret;

	ret = vfs_resolve_mount(path, resolved,
				sizeof(resolved), &mnt, &subpath);
	if (ret)
		return log_msg_ret("rlm", ret);

	return fs_readlink(vfs_mount_target(mnt), subpath, buf, size);
}

int vfs_statfs(const char *path, struct fs_statfs *stats)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct fs_dirent dent;
	struct udevice *mnt;
	const char *subpath;
	int ret;

	ret = vfs_resolve_mount(path, resolved,
				sizeof(resolved), &mnt, &subpath);
	if (ret)
		return log_msg_ret("dfm", ret);

	/* The path must exist, as well as the filesystem which holds it */
	ret = vfs_stat(path, &dent);
	if (ret)
		return log_msg_ret("dfs", ret);

	return fs_do_statfs(vfs_mount_target(mnt), stats);
}

int vfs_unlink(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *fs;
	int ret;

	ret = vfs_find_fs(path, resolved, &fs, &subpath);
	if (ret)
		return log_msg_ret("vun", ret);

	return fs_do_unlink(fs, subpath);
}

int vfs_mkdir(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *fs;
	int ret;

	ret = vfs_find_fs(path, resolved, &fs, &subpath);
	if (ret)
		return log_msg_ret("vmk", ret);

	return fs_do_mkdir(fs, subpath);
}

int vfs_rmdir(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *fs;
	int ret;

	ret = vfs_find_fs(path, resolved, &fs, &subpath);
	if (ret)
		return log_msg_ret("vrd", ret);

	return fs_do_rmdir(fs, subpath);
}

int vfs_stat(const char *path, struct fs_dirent *dent)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct fs_dir_stream *strm;
	struct udevice *dir, *mnt;
	struct fs_dirent entry;
	const char *subpath;
	char *leaf;
	int ret;

	/*
	 * The root, and the root of a mounted filesystem, are not entries in
	 * a directory which can be read, so describe them here
	 */
	ret = vfs_resolve_mount(path, resolved, sizeof(resolved), &mnt,
				&subpath);
	if (ret)
		return log_msg_ret("vsm", ret);
	if (!*subpath || !strcmp("/", subpath)) {
		const char *name = strrchr(resolved, '/');

		memset(dent, '\0', sizeof(*dent));
		dent->type = FS_DT_DIR;
		strlcpy(dent->name, name && name[1] ? name + 1 : "/",
			sizeof(dent->name));

		return 0;
	}

	ret = vfs_resolve_dir(path, &dir, &leaf);
	if (ret)
		return log_msg_ret("vsd", ret);

	ret = dir_stat(dir, leaf, dent);
	if (ret != -ENOSYS) {
		free(leaf);
		return ret;
	}

	/* Scan the directory for the matching entry */
	ret = dir_open(dir, &strm);
	if (ret) {
		free(leaf);
		return log_msg_ret("vso", ret);
	}

	while (!(ret = dir_read(dir, strm, &entry))) {
		if (!strcmp(entry.name, leaf)) {
			*dent = entry;
			dir_close(dir, strm);
			free(leaf);
			return 0;
		}
	}

	dir_close(dir, strm);
	free(leaf);

	return log_msg_ret("vsn", -ENOENT);
}

int vfs_opendir(const char *path, struct vfs_dir *dir)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *mnt;
	int ret;

	ret = vfs_resolve_mount(path, resolved, sizeof(resolved), &mnt,
				&subpath);
	if (ret)
		return log_msg_ret("vom", ret);

	ret = fs_lookup_dir(vfs_mount_target(mnt), subpath, &dir->dev);
	if (ret)
		return log_msg_ret("vol", ret);

	ret = dir_open(dir->dev, &dir->strm);
	if (ret)
		return log_msg_ret("voo", ret);

	return 0;
}

int vfs_readdir(struct vfs_dir *dir, struct fs_dirent *dent)
{
	return dir_read(dir->dev, dir->strm, dent);
}

int vfs_closedir(struct vfs_dir *dir)
{
	return dir_close(dir->dev, dir->strm);
}

char *vfs_join(const char *dir, const char *name)
{
	int len = strlen(dir);
	char *path;

	path = malloc(len + strlen(name) + 2);
	if (!path)
		return NULL;
	sprintf(path, "%s%s%s", dir, len && dir[len - 1] == '/' ? "" : "/",
		name);

	return path;
}

int vfs_unlink_recursive(const char *path)
{
	char resolved[FILE_MAX_PATH_LEN];
	struct fs_dirent dent;
	const char *subpath;
	struct alist names;
	struct udevice *mnt;
	struct vfs_dir dir;
	char **namep;
	int ret;

	/* Do not take a filesystem out from under its mount */
	ret = vfs_resolve_mount(path, resolved, sizeof(resolved), &mnt,
				&subpath);
	if (ret)
		return log_msg_ret("vrm", ret);
	if (!*subpath || !strcmp("/", subpath))
		return log_msg_ret("vrb", -EBUSY);

	ret = vfs_stat(path, &dent);
	if (ret)
		return log_msg_ret("vrs", ret);
	if (dent.type != FS_DT_DIR)
		return vfs_unlink(path);

	/*
	 * Collect the names before removing anything, since a filesystem may
	 * not cope with entries going away while the directory is being read
	 */
	ret = vfs_opendir(path, &dir);
	if (ret)
		return log_msg_ret("vro", ret);
	alist_init_struct(&names, char *);
	while (!vfs_readdir(&dir, &dent)) {
		char *name;

		if (!strcmp(".", dent.name) || !strcmp("..", dent.name))
			continue;
		name = vfs_join(path, dent.name);
		if (!name || !alist_add(&names, name)) {
			free(name);
			ret = -ENOMEM;
			break;
		}
	}
	vfs_closedir(&dir);

	alist_for_each(namep, &names) {
		if (!ret)
			ret = vfs_unlink_recursive(*namep);
		free(*namep);
	}
	alist_uninit(&names);
	if (ret)
		return log_msg_ret("vrc", ret);

	return vfs_rmdir(path);
}

int vfs_mkdir_parents(const char *path)
{
	struct fs_dirent dent;
	char *copy, *p;
	int ret = 0;

	copy = strdup(path);
	if (!copy)
		return log_msg_ret("vpc", -ENOMEM);

	/* Create each directory in the path which does not exist yet */
	for (p = copy; !ret && p; ) {
		p = strchr(p + 1, '/');
		if (p)
			*p = '\0';
		ret = vfs_stat(copy, &dent);
		if (ret == -ENOENT)
			ret = vfs_mkdir(copy);
		else if (!ret && dent.type != FS_DT_DIR)
			ret = -ENOTDIR;
		if (p)
			*p = '/';
	}
	free(copy);
	if (ret)
		return log_msg_ret("vpm", ret);

	return 0;
}

int fs_mount_blkdev_auto(struct blk_desc *desc, int part_num,
			 struct disk_partition *part, const char *mountpoint)
{
	struct driver *drv = ll_entry_start(struct driver, driver);
	const int n_ents = ll_entry_count(struct driver, driver);
	int i;

	for (i = 0; i < n_ents; i++, drv++) {
		const char *name = drv->name;
		int len = strlen(name);
		char type[30];
		int ret;

		if (drv->id != UCLASS_FS)
			continue;

		/* Strip "_fs" suffix to get the type name */
		if (len < 4 || strcmp(name + len - 3, "_fs"))
			continue;

		strlcpy(type, name, min((int)sizeof(type), len - 2));

		ret = fs_mount_blkdev(type, desc, part_num, part, mountpoint);
		if (!ret)
			return 0;
		if (ret == -EBUSY)
			return log_msg_ret("fmb", ret);
	}

	return -ENODEV;
}

int fs_mount_blkdev(const char *type, struct blk_desc *desc, int part_num,
		    struct disk_partition *part, const char *mountpoint)
{
	char resolved[FILE_MAX_PATH_LEN];
	static int blkfs_count;
	char drv_name[30], dev_name[30];
	struct udevice *vfs, *mnt, *dir, *dev;
	const char *subpath;
	struct fs_plat *plat;
	char *str;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("fmi", -ENXIO);

	mountpoint = vfs_path_resolve(vfs_getcwd(), mountpoint,
				      resolved, sizeof(resolved));
	if (!mountpoint)
		return log_msg_ret("fmp", -ENAMETOOLONG);

	snprintf(drv_name, sizeof(drv_name), "%s_fs", type);
	snprintf(dev_name, sizeof(dev_name), "%s.%d", drv_name, blkfs_count);

	str = strdup(dev_name);
	if (!str)
		return -ENOMEM;

	ret = device_bind_driver(dm_root(), drv_name, str, &dev);
	if (ret) {
		free(str);
		return log_msg_ret("fmb", ret);
	}
	device_set_name_alloced(dev);

	/* Set block device info in uclass platdata before probing */
	plat = dev_get_uclass_plat(dev);
	plat->desc = desc;
	plat->part_num = part_num;
	plat->part = *part;

	ret = device_probe(dev);
	if (ret) {
		device_unbind(dev);
		return log_msg_ret("fmp", ret);
	}

	/* Check if the mountpoint is already in use */
	ret = vfs_find_mount(vfs, mountpoint, &mnt, &subpath);
	if (!ret && mnt && !*subpath) {
		device_remove(dev, DM_REMOVE_NORMAL);
		device_unbind(dev);
		return log_msg_ret("fme", -EBUSY);
	}

	ret = vfs_resolve(vfs, mountpoint, &dir);
	if (ret) {
		device_remove(dev, DM_REMOVE_NORMAL);
		device_unbind(dev);
		return log_msg_ret("fmr", ret);
	}

	ret = vfs_mount(vfs, dir, dev);
	if (ret) {
		device_remove(dev, DM_REMOVE_NORMAL);
		device_unbind(dev);
		return log_msg_ret("fmm", ret);
	}

	/* The device exists only for this mount, so goes when it does */
	if (!find_mount_by_target(dev, &mnt)) {
		struct vfsmount *mnt_priv = dev_get_uclass_priv(mnt);

		mnt_priv->owned = true;
	}
	blkfs_count++;

	return 0;
}

int vfs_find_blk(struct blk_desc *desc, int part_num, struct udevice **mntp)
{
	struct vfsmount *mnt;
	struct udevice *dev;

	vfs_foreach_mount(mnt, dev) {
		struct fs_plat *plat = dev_get_uclass_plat(mnt->target);

		if (plat->desc == desc && plat->part_num == part_num) {
			*mntp = dev;
			return 0;
		}
	}

	return -ENOENT;
}

int vfs_mount_blk(struct blk_desc *desc, int part_num, char *path, int size)
{
	char mountpoint[FILE_MAX_PATH_LEN];
	struct disk_partition info;
	struct udevice *mnt;
	int ret;

	ret = vfs_init();
	if (ret)
		return log_msg_ret("vmi", ret);
	if (!vfs_find_blk(desc, part_num, &mnt)) {
		ret = vfs_mount_path(mnt, mountpoint, sizeof(mountpoint));
		if (ret)
			return log_msg_ret("vmf", ret);
		if (strlen(mountpoint) >= size)
			return log_msg_ret("vmt", -ENOSPC);
		strcpy(path, mountpoint);

		return 0;
	}

	if (part_num)
		ret = part_get_info(desc, part_num, &info);
	else
		ret = part_get_info_whole_disk(desc, &info);
	if (ret)
		return log_msg_ret("vmp", ret);

	snprintf(mountpoint, sizeof(mountpoint), "/mnt/%s%d",
		 blk_get_uclass_name(desc->uclass_id), desc->devnum);
	if (part_num)
		snprintf(mountpoint + strlen(mountpoint),
			 sizeof(mountpoint) - strlen(mountpoint), ".%d",
			 part_num);
	if (strlen(mountpoint) >= size)
		return log_msg_ret("vms", -ENOSPC);

	/* only one missing directory is created for a mount point */
	ret = vfs_mkdir_parents("/mnt");
	if (ret)
		return log_msg_ret("vmd", ret);

	ret = fs_mount_blkdev_auto(desc, part_num, &info, mountpoint);
	if (ret)
		return log_msg_ret("vmm", ret);
	strcpy(path, mountpoint);

	return 0;
}

int vfs_read_file(const char *path, void *buf, loff_t pos, long size,
		  long *actualp)
{
	struct udevice *fil;
	long actual;
	int ret;

	ret = vfs_open_file(path, DIR_O_RDONLY, &fil);
	if (ret)
		return log_msg_ret("vro", ret);
	actual = file_read_at(fil, buf, pos, size);
	file_close(fil);
	if (actual < 0)
		return log_msg_ret("vrr", actual);
	*actualp = actual;

	return 0;
}

int vfs_write_file(const char *path, const void *buf, loff_t pos, long size,
		   long *actualp)
{
	struct udevice *fil;
	long actual;
	int ret;

	ret = vfs_open_file(path, DIR_O_RDWR, &fil);
	if (ret)
		return log_msg_ret("vwo", ret);
	actual = file_write_at(fil, buf, pos, size);
	file_close(fil);
	if (actual < 0)
		return log_msg_ret("vww", actual);
	*actualp = actual;

	return 0;
}

/**
 * mount_nodev() - Create and mount a filesystem which needs no device
 *
 * @vfs: VFS root
 * @drv: Driver for the filesystem (UCLASS_FS)
 * @name: Name for the filesystem device, which is copied
 * @mountpoint: Absolute path to mount it on
 * Return: 0 if OK, -EBUSY if something is mounted there already, other -ve on
 *	error
 */
static int mount_nodev(struct udevice *vfs, struct driver *drv,
		       const char *name, const char *mountpoint)
{
	struct udevice *mnt, *dir, *dev;
	const char *subpath;
	char *str;
	int ret;

	ret = vfs_find_mount(vfs, mountpoint, &mnt, &subpath);
	if (!ret && mnt && !*subpath)
		return log_msg_ret("fne", -EBUSY);

	str = strdup(name);
	if (!str)
		return -ENOMEM;
	ret = device_bind_with_driver_data(dm_root(), drv, str, 0,
					   ofnode_null(), &dev);
	if (ret) {
		free(str);
		return log_msg_ret("fnb", ret);
	}
	device_set_name_alloced(dev);

	ret = device_probe(dev);
	if (!ret)
		ret = vfs_resolve(vfs, mountpoint, &dir);
	if (!ret)
		ret = vfs_mount(vfs, dir, dev);
	if (ret) {
		device_remove(dev, DM_REMOVE_NORMAL);
		device_unbind(dev);
		return log_msg_ret("fnm", ret);
	}

	/* The device exists only for this mount, so goes when it does */
	if (!find_mount_by_target(dev, &mnt)) {
		struct vfsmount *mnt_priv = dev_get_uclass_priv(mnt);

		mnt_priv->owned = true;
	}

	return 0;
}

int fs_mount_nodev(const char *type, const char *mountpoint)
{
	char resolved[FILE_MAX_PATH_LEN], dev_name[30];
	static int nodev_count;
	struct udevice *vfs;
	struct driver *drv;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("fni", -ENXIO);

	drv = lists_driver_lookup_name(type);
	if (!drv)
		return log_msg_ret("fnd", -ENOENT);
	if (drv->id != UCLASS_FS)
		return log_msg_ret("fnu", -EINVAL);

	mountpoint = vfs_path_resolve(vfs_getcwd(), mountpoint, resolved,
				      sizeof(resolved));
	if (!mountpoint)
		return log_msg_ret("fnp", -ENAMETOOLONG);

	snprintf(dev_name, sizeof(dev_name), "%s.%d", type, nodev_count);
	ret = mount_nodev(vfs, drv, dev_name, mountpoint);
	if (ret)
		return ret;
	nodev_count++;

	return 0;
}

#ifdef CONFIG_AUTO_COMPLETE
int vfs_complete(char *buf, const char *path, int maxv, char *cmdv[])
{
	char resolved[FILE_MAX_PATH_LEN];
	struct udevice *vfs, *mnt_dev, *dir;
	struct fs_dir_stream *strm;
	const char *subpath, *prefix;
	struct fs_dirent dent;
	int n = 0;

	vfs = vfs_root();
	if (!vfs)
		return 0;

	path = vfs_path_resolve(vfs_getcwd(), path, resolved, sizeof(resolved));
	if (!path)
		return 0;

	/*
	 * Split into directory part and prefix to match.
	 * "/host/ar" -> dir="/host", prefix="ar"
	 * "/host/"   -> dir="/host", prefix=""
	 * "/"        -> dir="/", prefix=""
	 */
	prefix = strrchr(path, '/');
	if (!prefix)
		return 0;
	prefix++;	/* skip the '/' */

	/* Complete from the root directory, giving the full path */
	if (prefix == path + 1) {
		if (fs_lookup_dir(vfs, "", &dir) || dir_open(dir, &strm))
			return 0;
		while (!dir_read(dir, strm, &dent)) {
			if (strncmp(dent.name, prefix, strlen(prefix)))
				continue;
			if (n >= maxv - 1)
				break;
			sprintf(buf, "/%s%s", dent.name,
				dent.type == FS_DT_DIR ? "/" : "");
			cmdv[n++] = buf;
			buf += strlen(buf) + 1;
		}
		dir_close(dir, strm);
		cmdv[n] = NULL;
		return n;
	}

	/* Resolve the directory portion */
	if (vfs_find_mount(vfs, path, &mnt_dev, &subpath))
		return 0;

	/* Get the directory part of subpath (everything before prefix) */
	{
		char dirpath[FILE_MAX_PATH_LEN];
		int dir_len;

		dir_len = prefix - 1 - (path + strlen(path) - strlen(subpath));
		if (dir_len < 0)
			dir_len = 0;
		memcpy(dirpath, subpath, dir_len);
		dirpath[dir_len] = '\0';

		if (fs_lookup_dir(vfs_mount_target(mnt_dev), dirpath, &dir))
			return 0;
	}

	if (dir_open(dir, &strm))
		return 0;

	while (!dir_read(dir, strm, &dent)) {
		if (strncmp(dent.name, prefix, strlen(prefix)))
			continue;
		if (n >= maxv - 1)
			break;
		strcpy(buf, dent.name);
		if (dent.type == FS_DT_DIR)
			strcat(buf, "/");
		cmdv[n++] = buf;
		buf += strlen(buf) + 1;
	}

	dir_close(dir, strm);
	cmdv[n] = NULL;

	return n;
}

int vfs_cmd_complete(int argc, char *const argv[], char last_char,
		     int maxv, char *cmdv[])
{
	static char complete_buf[2048];
	int space = last_char == '\0' || isblank(last_char);

	/* Complete the last argument as a path */
	if (space && argc >= 1)
		return vfs_complete(complete_buf, "", maxv, cmdv);
	if (!space && argc >= 2)
		return vfs_complete(complete_buf, argv[argc - 1], maxv, cmdv);

	return 0;
}
#endif

struct udevice *vfs_root(void)
{
	struct udevice *dev;

	if (uclass_find_device_by_name(UCLASS_FS, "vfs_rootfs", &dev))
		return NULL;
	if (!device_active(dev))
		return NULL;

	return dev;
}

int vfs_init(void)
{
	struct udevice *dev;
	int ret;

	/* Already initialised? */
	dev = vfs_root();
	if (dev)
		return 0;

	ret = device_bind_driver(dm_root(), "vfs_rootfs", "vfs_rootfs", &dev);
	if (ret)
		return log_msg_ret("vib", ret);

	ret = device_probe(dev);
	if (ret)
		return log_msg_ret("vip", ret);

	ret = fs_mount(dev);
	if (ret)
		return log_msg_ret("vim", ret);

	if (IS_ENABLED(CONFIG_FS_DEVFS)) {
		ret = mount_nodev(dev, DM_DRIVER_GET(devfs), "devfs", "/dev");
		if (ret)
			return log_msg_ret("vid", ret);
	}

	return 0;
}

static int vfs_rootfs_statfs(struct udevice *dev, struct fs_statfs *stats)
{
	struct vfs_priv *priv = dev_get_priv(dev);

	return ramfs_statfs(&priv->rfs, stats);
}

static const struct fs_ops vfs_rootfs_ops = {
	.mount		= vfs_rootfs_mount,
	.unmount	= vfs_rootfs_unmount,
	.lookup_dir	= vfs_rootfs_lookup_dir,
	.mkdir		= vfs_rootfs_mkdir,
	.rmdir		= vfs_rootfs_rmdir,
	.unlink		= vfs_rootfs_unlink,
	.rename		= vfs_rootfs_rename,
	.ln		= vfs_rootfs_ln,
	.readlink	= vfs_rootfs_readlink,
	.statfs		= vfs_rootfs_statfs,
};

U_BOOT_DRIVER(vfs_rootfs) = {
	.name		= "vfs_rootfs",
	.id		= UCLASS_FS,
	.ops		= &vfs_rootfs_ops,
	.probe		= vfs_rootfs_probe,
	.remove		= vfs_rootfs_remove,
	.priv_auto	= sizeof(struct vfs_priv),
};

EVENT_SPY_SIMPLE(EVT_LAST_STAGE_INIT, vfs_init);
