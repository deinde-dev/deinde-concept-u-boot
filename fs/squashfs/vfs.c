// SPDX-License-Identifier: GPL-2.0+
/*
 * SquashFS driver for the VFS layer
 *
 * Wraps the existing SquashFS implementation to provide UCLASS_FS, UCLASS_DIR
 * and UCLASS_FILE devices. SquashFS is read-only.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_FS

#include <dir.h>
#include <dm.h>
#include <file.h>
#include <fs.h>
#include <iovec.h>
#include <log.h>
#include <squashfs.h>
#include <vfs.h>
#include <dm/device-internal.h>
#include "sqfs_filesystem.h"

/**
 * struct sqfs_dir_priv - Private info for SquashFS directory devices
 *
 * @strm: Directory stream from sqfs_opendir(), or NULL
 */
struct sqfs_dir_priv {
	struct fs_dir_stream *strm;
};

/**
 * struct sqfs_file_priv - Private info for SquashFS file devices
 *
 * @path: Full path within the SquashFS filesystem
 */
struct sqfs_file_priv {
	char path[FILE_MAX_PATH_LEN];
};

/**
 * sqfs_vfs_select() - Make the SquashFS code use the partition of a device
 *
 * The SquashFS code works on one partition at a time, which each mount sets
 * up when it is used, so that several SquashFS filesystems can be mounted at
 * once
 *
 * @dev: Filesystem, directory or file device
 * Return: 0 if OK, -EIO if the partition no longer holds a SquashFS filesystem
 */
static int sqfs_vfs_select(struct udevice *dev)
{
	struct fs_plat *plat;

	while (device_get_uclass_id(dev) != UCLASS_FS)
		dev = dev_get_parent(dev);
	plat = dev_get_uclass_plat(dev);
	if (sqfs_select(plat->desc, &plat->part))
		return log_msg_ret("svs", -EIO);

	return 0;
}

static int sqfs_vfs_mount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);
	struct fs_plat *plat = dev_get_uclass_plat(dev);

	if (uc_priv->mounted)
		return log_msg_ret("smm", -EISCONN);
	if (!plat->desc)
		return log_msg_ret("smd", -ENODEV);
	if (sqfs_select(plat->desc, &plat->part))
		return log_msg_ret("smf", -EINVAL);
	uc_priv->mounted = true;

	return 0;
}

static int sqfs_vfs_unmount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);

	if (!uc_priv->mounted)
		return log_msg_ret("suu", -ENOTCONN);
	sqfs_close();
	uc_priv->mounted = false;

	return 0;
}

static int sqfs_vfs_lookup_dir(struct udevice *dev, const char *path,
			       struct udevice **dirp)
{
	struct udevice *dir;
	int ret;

	ret = dir_add_probe(dev, DM_DRIVER_GET(squashfs_vfs_dir), path, &dir);
	if (ret)
		return log_msg_ret("sld", ret);
	*dirp = dir;

	return 0;
}

static int sqfs_vfs_readlink(struct udevice *dev, const char *path, char *buf,
			     int size)
{
	int ret;

	ret = sqfs_vfs_select(dev);
	if (ret)
		return ret;

	return sqfs_readlink(path, buf, size);
}

static const struct fs_ops sqfs_vfs_ops = {
	.mount		= sqfs_vfs_mount,
	.unmount	= sqfs_vfs_unmount,
	.lookup_dir	= sqfs_vfs_lookup_dir,
	.readlink	= sqfs_vfs_readlink,
};

U_BOOT_DRIVER(squashfs_fs) = {
	.name	= "squashfs_fs",
	.id	= UCLASS_FS,
	.ops	= &sqfs_vfs_ops,
};

static int sqfs_dir_open(struct udevice *dev, struct fs_dir_stream *strm)
{
	struct sqfs_dir_priv *priv = dev_get_priv(dev);
	struct dir_uc_priv *uc_priv = dev_get_uclass_priv(dev);
	int ret;

	ret = sqfs_vfs_select(dev);
	if (ret)
		return ret;
	ret = sqfs_opendir(*uc_priv->path ? uc_priv->path : "/", &priv->strm);
	if (ret)
		return log_msg_ret("sdo", ret);

	return 0;
}

static int sqfs_dir_read(struct udevice *dev, struct fs_dir_stream *strm,
			 struct fs_dirent *dent)
{
	struct sqfs_dir_priv *priv = dev_get_priv(dev);
	struct fs_dirent *sqfs_dent;
	int ret;

	ret = sqfs_vfs_select(dev);
	if (ret)
		return ret;
	ret = sqfs_readdir(priv->strm, &sqfs_dent);
	if (ret == -SQFS_STOP_READDIR)
		return -ENOENT;
	if (ret)
		return log_msg_ret("sdr", ret);
	memcpy(dent, sqfs_dent, sizeof(*dent));

	return 0;
}

static int sqfs_dir_close(struct udevice *dev, struct fs_dir_stream *strm)
{
	struct sqfs_dir_priv *priv = dev_get_priv(dev);

	sqfs_closedir(priv->strm);
	priv->strm = NULL;

	return 0;
}

static ssize_t sqfs_read_iter(struct udevice *dev, struct iov_iter *iter,
			      loff_t pos)
{
	struct sqfs_file_priv *priv = dev_get_priv(dev);
	loff_t actual;
	int ret;

	ret = sqfs_vfs_select(dev);
	if (ret)
		return ret;
	ret = sqfs_read(priv->path, iter_iov_ptr(iter), pos,
			iter_iov_avail(iter), &actual);
	if (ret)
		return log_msg_ret("sfr", ret);
	iter_advance(iter, actual);

	return actual;
}

static struct file_ops sqfs_file_ops = {
	.read_iter	= sqfs_read_iter,
};

U_BOOT_DRIVER(squashfs_vfs_file) = {
	.name		= "squashfs_vfs_file",
	.id		= UCLASS_FILE,
	.ops		= &sqfs_file_ops,
	.priv_auto	= sizeof(struct sqfs_file_priv),
};

static int sqfs_dir_open_file(struct udevice *dir, const char *leaf,
			      enum dir_open_flags_t oflags,
			      struct udevice **filp)
{
	struct dir_uc_priv *uc_priv = dev_get_uclass_priv(dir);
	char path[FILE_MAX_PATH_LEN];
	struct sqfs_file_priv *priv;
	struct udevice *dev;
	loff_t size;
	int ret;

	if (oflags != DIR_O_RDONLY)
		return log_msg_ret("sor", -EROFS);
	snprintf(path, sizeof(path), "%s/%s", uc_priv->path, leaf);

	ret = sqfs_vfs_select(dir);
	if (ret)
		return ret;
	if (!sqfs_exists(path))
		return log_msg_ret("soe", -ENOENT);
	ret = sqfs_size(path, &size);
	if (ret)
		return log_msg_ret("sos", ret);

	ret = file_add_probe(dir, DM_DRIVER_REF(squashfs_vfs_file), leaf, size,
			     oflags, &dev);
	if (ret)
		return log_msg_ret("sop", ret);
	priv = dev_get_priv(dev);
	strlcpy(priv->path, path, sizeof(priv->path));
	*filp = dev;

	return 0;
}

static struct dir_ops sqfs_dir_ops = {
	.open		= sqfs_dir_open,
	.read		= sqfs_dir_read,
	.close		= sqfs_dir_close,
	.open_file	= sqfs_dir_open_file,
};

U_BOOT_DRIVER(squashfs_vfs_dir) = {
	.name		= "squashfs_vfs_dir",
	.id		= UCLASS_DIR,
	.ops		= &sqfs_dir_ops,
	.priv_auto	= sizeof(struct sqfs_dir_priv),
};
