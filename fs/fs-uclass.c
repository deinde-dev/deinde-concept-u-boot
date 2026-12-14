// SPDX-License-Identifier: GPL-2.0
/*
 * Implementation of a filesystem, e.g. on a partition
 *
 * Copyright 2025 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_FS

#include <blk.h>
#include <bootdev.h>
#include <bootflow.h>
#include <bootmeth.h>
#include <dir.h>
#include <dm.h>
#include <fs.h>
#include <malloc.h>
#include <vfs.h>
#include <dm/device-internal.h>

int fs_split_path(const char *fname, char **subdirp, const char **leafp)
{
	const char *last_slash;
	char *subdir;

	if (!*fname)
		return log_msg_ret("fsp", -EINVAL);

	last_slash = strrchr(fname, '/');
	if (last_slash) {
		int dir_len = last_slash - fname;

		if (!dir_len)
			dir_len = 1;	/* root "/" */
		subdir = malloc(dir_len + 1);
		if (!subdir)
			return log_msg_ret("fsp", -ENOMEM);
		memcpy(subdir, fname, dir_len);
		subdir[dir_len] = '\0';
		*leafp = last_slash + 1;
	} else {
		subdir = strdup("");
		if (!subdir)
			return log_msg_ret("fsp", -ENOMEM);
		*leafp = fname;
	}
	*subdirp = subdir;

	return 0;
}

void fs_split_path_inplace(char *fname, const char **dirp, const char **leafp)
{
	char *last_slash;

	last_slash = strrchr(fname, '/');
	if (last_slash) {
		*leafp = last_slash + 1;
		*last_slash = '\0';
		*dirp = fname;
	} else {
		*leafp = fname;
		*dirp = "";
	}
}

int fs_lookup_dir(struct udevice *dev, const char *path, struct udevice **dirp)
{
	struct fs_ops *ops = fs_get_ops(dev);
	struct udevice *dir;
	int ret;

	if (!path || !strcmp("/", path))
		path = "";

	/* see if we already have this directory */
	device_foreach_child(dir, dev) {
		struct dir_uc_priv *priv;

		if (!device_active(dir))
			continue;
		if (device_get_uclass_id(dir) != UCLASS_DIR)
			continue;

		priv = dev_get_uclass_priv(dir);
		log_debug("dir %s '%s' '%s'\n", dir->name, path, priv->path);
		if (!strcmp(path, priv->path)) {
			*dirp = dir;
			log_debug("found: dev '%s'\n", dir->name);
			return 0;
		}
	}

	ret = ops->lookup_dir(dev, path, &dir);
	if (ret)
		return log_msg_ret("fld", ret);

	*dirp = dir;

	return 0;
}

int fs_mount(struct udevice *dev)
{
	struct fs_plat *plat = dev_get_uclass_plat(dev);
	struct fs_ops *ops = fs_get_ops(dev);
	int ret;

	ret = ops->mount(dev);
	if (ret)
		return log_msg_ret("fsm", ret);

	/*
	 * A filesystem on a block device is found through the bootdev of the
	 * block device, the VFS root holds only the directories which other
	 * filesystems are mounted on and a pseudo filesystem has nothing to
	 * boot
	 */
	if (plat->desc || plat->pseudo ||
	    (IS_ENABLED(CONFIG_VFS) && dev == vfs_root()))
		return 0;

	ret = bootdev_setup_for_dev(dev, "fs_bootdev");
	if (ret)
		return log_msg_ret("fss", ret);

	return 0;
}

int fs_do_ln(struct udevice *dev, const char *path, const char *target)
{
	struct fs_ops *ops = fs_get_ops(dev);

	if (!ops->ln)
		return log_msg_ret("fln", -ENOSYS);

	return ops->ln(dev, path, target);
}

/**
 * fs_dir_under() - Check whether a directory is at or below a path
 *
 * @dir: Directory device (UCLASS_DIR)
 * @path: Path within the filesystem, with no leading or trailing '/'
 * @len: Length of @path
 * Return: true if @dir is the directory at @path or is within it
 */
static bool fs_dir_under(struct udevice *dir, const char *path, int len)
{
	struct dir_uc_priv *uc_priv;

	if (device_get_uclass_id(dir) != UCLASS_DIR)
		return false;
	uc_priv = dev_get_uclass_priv(dir);
	if (!uc_priv->path || strncmp(uc_priv->path, path, len))
		return false;

	return !uc_priv->path[len] || uc_priv->path[len] == '/';
}

/**
 * fs_forget_dirs() - Drop the cached directories at or below a path
 *
 * Once a directory is removed or renamed, any directory device for it, or for
 * a directory within it, refers to a path which is not there any more. When
 * @check is true, nothing is dropped, but -EBUSY is returned if one of these
 * directories has something mounted on it.
 *
 * @dev: Filesystem device
 * @path: Path of the directory within the filesystem
 * @check: true to check whether the directories are in use, false to drop them
 * Return: 0 if OK, -EBUSY if @check and a directory is a mount point, other -ve
 *	on error
 */
static int fs_forget_dirs(struct udevice *dev, const char *path, bool check)
{
	struct udevice *dir, *next;
	int len, ret;

	while (*path == '/')
		path++;
	len = strlen(path);
	while (len && path[len - 1] == '/')
		len--;
	if (!len)
		return 0;

	device_foreach_child_safe(dir, next, dev) {
		if (!fs_dir_under(dir, path, len))
			continue;

		if (check) {
			if (IS_ENABLED(CONFIG_VFS) && vfs_is_mount_point(dir))
				return log_msg_ret("ffb", -EBUSY);
			continue;
		}

		ret = device_remove(dir, DM_REMOVE_NORMAL);
		if (!ret)
			ret = device_unbind(dir);
		if (ret)
			return log_msg_ret("ffd", ret);
	}

	return 0;
}

int fs_do_rename(struct udevice *dev, const char *old_path,
		 const char *new_path)
{
	struct fs_ops *ops = fs_get_ops(dev);
	int ret;

	if (!ops->rename)
		return log_msg_ret("frn", -ENOSYS);

	/* An empty directory at @new_path is replaced, so check it too */
	ret = fs_forget_dirs(dev, old_path, true);
	if (!ret)
		ret = fs_forget_dirs(dev, new_path, true);
	if (ret)
		return ret;

	ret = ops->rename(dev, old_path, new_path);
	if (ret)
		return ret;

	ret = fs_forget_dirs(dev, old_path, false);
	if (ret)
		return ret;

	return fs_forget_dirs(dev, new_path, false);
}

int fs_readlink(struct udevice *dev, const char *path, char *buf, int size)
{
	struct fs_ops *ops = fs_get_ops(dev);

	if (!ops->readlink)
		return log_msg_ret("frl", -ENOSYS);

	return ops->readlink(dev, path, buf, size);
}

int fs_do_statfs(struct udevice *dev, struct fs_statfs *stats)
{
	struct fs_ops *ops = fs_get_ops(dev);

	if (!ops->statfs)
		return log_msg_ret("fss", -ENOSYS);

	return ops->statfs(dev, stats);
}

int fs_do_unlink(struct udevice *dev, const char *path)
{
	struct fs_ops *ops = fs_get_ops(dev);

	if (!ops->unlink)
		return log_msg_ret("fsu", -ENOSYS);

	return ops->unlink(dev, path);
}

int fs_do_mkdir(struct udevice *dev, const char *path)
{
	struct fs_ops *ops = fs_get_ops(dev);

	if (!ops->mkdir)
		return log_msg_ret("fsm", -ENOSYS);

	return ops->mkdir(dev, path);
}

int fs_do_rmdir(struct udevice *dev, const char *path)
{
	struct fs_ops *ops = fs_get_ops(dev);
	int ret;

	if (!ops->rmdir)
		return log_msg_ret("fsr", -ENOSYS);

	ret = fs_forget_dirs(dev, path, true);
	if (ret)
		return ret;

	ret = ops->rmdir(dev, path);
	if (ret)
		return ret;

	return fs_forget_dirs(dev, path, false);
}

int fs_unmount(struct udevice *dev)
{
	struct fs_ops *ops = fs_get_ops(dev);

	return ops->unmount(dev);
}

#if IS_ENABLED(CONFIG_BOOTSTD)
static int fs_get_bootflow(struct udevice *dev, struct bootflow_iter *iter,
			   struct bootflow *bflow)
{
	struct udevice *fsdev = dev_get_parent(dev);
	struct fs_plat *plat = dev_get_uclass_plat(fsdev);
	char name[60];
	int ret;

	log_debug("get_bootflow fs '%s'\n", fsdev->name);

	/*
	 * The bootmeths read files through the block device and partition,
	 * but only a filesystem with no block device has a bootdev, so there
	 * is nothing to find until they can read from such a filesystem
	 */
	if (!plat->desc || !plat->desc->bdev)
		return log_msg_ret("blk", -ENOENT);

	bflow->blk = plat->desc->bdev;
	bflow->part = plat->part_num;

	snprintf(name, sizeof(name), "%s.bootflow", fsdev->name);
	bflow->name = strdup(name);
	if (!bflow->name)
		return log_msg_ret("nam", -ENOMEM);

	bflow->state = BOOTFLOWST_MEDIA;

	ret = bootmeth_check(bflow->method, iter);
	if (ret)
		return log_msg_ret("chk", ret);

	/* Let the bootmeth discover files (extlinux.conf, boot.scr, etc.) */
	ret = bootmeth_read_bootflow(bflow->method, bflow);
	if (ret)
		return log_msg_ret("rd", ret);

	return 0;
}

static int fs_bootdev_bind(struct udevice *dev)
{
	struct bootdev_uc_plat *ucp = dev_get_uclass_plat(dev);

	/*
	 * we don't know what priority to give this, so pick something a little
	 * slow for now
	 */
	ucp->prio = BOOTDEVP_3_INTERNAL_SLOW;

	return 0;
}

static int fs_bootdev_hunt(struct bootdev_hunter *info, bool show)
{
	struct udevice *dev;
	int ret;

	/*
	 * mount all filesystems, which will create bootdevs for each; those
	 * already mounted, such as the VFS root, have their bootdev already
	 */
	uclass_foreach_dev_probe(UCLASS_FS, dev) {
		ret = fs_mount(dev);
		if (ret && ret != -EISCONN)
			log_warning("Failed to mount filesystem '%s'\n",
				    dev->name);
	}

	return 0;
}

struct bootdev_ops fs_bootdev_ops = {
	.get_bootflow	= fs_get_bootflow,
};

static const struct udevice_id fs_bootdev_ids[] = {
	{ .compatible = "u-boot,bootdev-fs" },
	{ }
};

U_BOOT_DRIVER(fs_bootdev) = {
	.name		= "fs_bootdev",
	.id		= UCLASS_BOOTDEV,
	.ops		= &fs_bootdev_ops,
	.bind		= fs_bootdev_bind,
	.of_match	= fs_bootdev_ids,
};

BOOTDEV_HUNTER(fs_bootdev_hunter) = {
	.prio		= BOOTDEVP_3_INTERNAL_SLOW,
	.uclass		= UCLASS_FS,
	.hunt		= fs_bootdev_hunt,
	.drv		= DM_DRIVER_REF(fs_bootdev),
};
#endif /* BOOTSTD */

UCLASS_DRIVER(fs) = {
	.name	= "fs",
	.id	= UCLASS_FS,
	.per_device_auto	= sizeof(struct fs_priv),
	.per_device_plat_auto	= sizeof(struct fs_plat),
};
