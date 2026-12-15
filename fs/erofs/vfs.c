// SPDX-License-Identifier: GPL-2.0+
/*
 * EROFS driver for the VFS layer
 *
 * Wraps the existing EROFS implementation to provide UCLASS_FS, UCLASS_DIR and
 * UCLASS_FILE devices. EROFS is read-only.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_FS

#include <dir.h>
#include <dm.h>
#include <erofs.h>
#include <file.h>
#include <fs.h>
#include <iovec.h>
#include <log.h>
#include <vfs.h>
#include <dm/device-internal.h>

/**
 * struct erofs_dir_priv - Private info for EROFS directory devices
 *
 * @strm: Directory stream from erofs_opendir(), or NULL
 */
struct erofs_dir_priv {
	struct fs_dir_stream *strm;
};

/**
 * struct erofs_file_priv - Private info for EROFS file devices
 *
 * @path: Full path within the EROFS filesystem
 */
struct erofs_file_priv {
	char path[FILE_MAX_PATH_LEN];
};

/**
 * erofs_vfs_select() - Make the EROFS code use the partition of a device
 *
 * The EROFS code works on one partition at a time, which each mount sets
 * up when it is used, so that several EROFS filesystems can be mounted at
 * once
 *
 * @dev: Filesystem, directory or file device
 * Return: 0 if OK, -EIO if the partition no longer holds an EROFS filesystem
 */
static int erofs_vfs_select(struct udevice *dev)
{
	struct fs_plat *plat;

	while (device_get_uclass_id(dev) != UCLASS_FS)
		dev = dev_get_parent(dev);
	plat = dev_get_uclass_plat(dev);
	if (erofs_select(plat->desc, &plat->part))
		return log_msg_ret("evs", -EIO);

	return 0;
}

static int erofs_vfs_mount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);
	struct fs_plat *plat = dev_get_uclass_plat(dev);

	if (uc_priv->mounted)
		return log_msg_ret("emm", -EISCONN);
	if (!plat->desc)
		return log_msg_ret("emd", -ENODEV);
	if (erofs_select(plat->desc, &plat->part))
		return log_msg_ret("emf", -EINVAL);
	uc_priv->mounted = true;

	return 0;
}

static int erofs_vfs_unmount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);

	if (!uc_priv->mounted)
		return log_msg_ret("euu", -ENOTCONN);
	erofs_close();
	uc_priv->mounted = false;

	return 0;
}

static int erofs_vfs_lookup_dir(struct udevice *dev, const char *path,
				struct udevice **dirp)
{
	struct udevice *dir;
	int ret;

	ret = dir_add_probe(dev, DM_DRIVER_GET(erofs_vfs_dir), path, &dir);
	if (ret)
		return log_msg_ret("eld", ret);
	*dirp = dir;

	return 0;
}

static int erofs_vfs_readlink(struct udevice *dev, const char *path, char *buf,
			      int size)
{
	int ret;

	ret = erofs_vfs_select(dev);
	if (ret)
		return ret;

	return erofs_readlink(path, buf, size);
}

static const struct fs_ops erofs_vfs_ops = {
	.mount		= erofs_vfs_mount,
	.unmount	= erofs_vfs_unmount,
	.lookup_dir	= erofs_vfs_lookup_dir,
	.readlink	= erofs_vfs_readlink,
};

U_BOOT_DRIVER(erofs_fs) = {
	.name	= "erofs_fs",
	.id	= UCLASS_FS,
	.ops	= &erofs_vfs_ops,
};

static int erofs_dir_open(struct udevice *dev, struct fs_dir_stream *strm)
{
	struct erofs_dir_priv *priv = dev_get_priv(dev);
	struct dir_uc_priv *uc_priv = dev_get_uclass_priv(dev);
	int ret;

	ret = erofs_vfs_select(dev);
	if (ret)
		return ret;
	ret = erofs_opendir(*uc_priv->path ? uc_priv->path : "/", &priv->strm);
	if (ret)
		return log_msg_ret("edo", ret);

	return 0;
}

static int erofs_dir_read(struct udevice *dev, struct fs_dir_stream *strm,
			  struct fs_dirent *dent)
{
	struct erofs_dir_priv *priv = dev_get_priv(dev);
	struct fs_dirent *erofs_dent;
	int ret;

	ret = erofs_vfs_select(dev);
	if (ret)
		return ret;
	ret = erofs_readdir(priv->strm, &erofs_dent);
	if (ret == 1)
		return -ENOENT;
	if (ret)
		return log_msg_ret("edr", ret);
	memcpy(dent, erofs_dent, sizeof(*dent));

	return 0;
}

static int erofs_dir_close(struct udevice *dev, struct fs_dir_stream *strm)
{
	struct erofs_dir_priv *priv = dev_get_priv(dev);

	erofs_closedir(priv->strm);
	priv->strm = NULL;

	return 0;
}

static ssize_t erofs_read_iter(struct udevice *dev, struct iov_iter *iter,
			       loff_t pos)
{
	struct erofs_file_priv *priv = dev_get_priv(dev);
	loff_t actual;
	int ret;

	ret = erofs_vfs_select(dev);
	if (ret)
		return ret;
	ret = erofs_read(priv->path, iter_iov_ptr(iter), pos,
			 iter_iov_avail(iter), &actual);
	if (ret)
		return log_msg_ret("efr", ret);
	iter_advance(iter, actual);

	return actual;
}

static struct file_ops erofs_file_ops = {
	.read_iter	= erofs_read_iter,
};

U_BOOT_DRIVER(erofs_vfs_file) = {
	.name		= "erofs_vfs_file",
	.id		= UCLASS_FILE,
	.ops		= &erofs_file_ops,
	.priv_auto	= sizeof(struct erofs_file_priv),
};

static int erofs_dir_open_file(struct udevice *dir, const char *leaf,
			       enum dir_open_flags_t oflags,
			       struct udevice **filp)
{
	struct dir_uc_priv *uc_priv = dev_get_uclass_priv(dir);
	char path[FILE_MAX_PATH_LEN];
	struct erofs_file_priv *priv;
	struct udevice *dev;
	loff_t size;
	int ret;

	if (oflags != DIR_O_RDONLY)
		return log_msg_ret("eor", -EROFS);
	snprintf(path, sizeof(path), "%s/%s", uc_priv->path, leaf);

	ret = erofs_vfs_select(dir);
	if (ret)
		return ret;
	if (!erofs_exists(path))
		return log_msg_ret("eoe", -ENOENT);
	ret = erofs_size(path, &size);
	if (ret)
		return log_msg_ret("eos", ret);

	ret = file_add_probe(dir, DM_DRIVER_REF(erofs_vfs_file), leaf, size,
			     oflags, &dev);
	if (ret)
		return log_msg_ret("eop", ret);
	priv = dev_get_priv(dev);
	strlcpy(priv->path, path, sizeof(priv->path));
	*filp = dev;

	return 0;
}

static struct dir_ops erofs_dir_ops = {
	.open		= erofs_dir_open,
	.read		= erofs_dir_read,
	.close		= erofs_dir_close,
	.open_file	= erofs_dir_open_file,
};

U_BOOT_DRIVER(erofs_vfs_dir) = {
	.name		= "erofs_vfs_dir",
	.id		= UCLASS_DIR,
	.ops		= &erofs_dir_ops,
	.priv_auto	= sizeof(struct erofs_dir_priv),
};
