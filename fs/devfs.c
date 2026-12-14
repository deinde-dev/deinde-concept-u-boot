// SPDX-License-Identifier: GPL-2.0+
/*
 * Filesystem which shows each block device, and each partition, as a file
 *
 * This is mounted on /dev so that a device can be used with the usual file
 * commands, for example to write an image to a partition with 'cp'. The
 * files are named after the block device, such as 'mmc1' for the whole
 * device and 'mmc1.2' for its second partition, as with the directories
 * under /mnt
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#define LOG_CATEGORY	UCLASS_FS

#include <blk.h>
#include <ctype.h>
#include <devfs.h>
#include <dir.h>
#include <dm.h>
#include <file.h>
#include <fs.h>
#include <fs_common.h>
#include <malloc.h>
#include <memalign.h>
#include <part.h>
#include <vfs.h>
#include <dm/device-internal.h>

/*
 * The position in the directory is held in the stream offset, with the
 * index of the block device in the upper bits and the next partition number
 * to try in the lower bits. Partition 0 is the whole device
 */
#define DEVFS_PART_BITS		16
#define DEVFS_PART_MASK		((1 << DEVFS_PART_BITS) - 1)

/**
 * struct devfs_file_priv - Information about an open device file
 *
 * @desc: Block device
 * @start: First block of the file on the device
 * @size: Size of the file in bytes
 */
struct devfs_file_priv {
	struct blk_desc *desc;
	lbaint_t start;
	u64 size;
};

/**
 * devfs_name() - Get the name of a block device or partition
 *
 * @desc: Block device
 * @part: Partition number, or 0 for the whole device
 * @buf: Buffer for the name
 * @size: Size of @buf
 */
static void devfs_name(struct blk_desc *desc, int part, char *buf, int size)
{
	int len;

	len = snprintf(buf, size, "%s%d", blk_get_uclass_name(desc->uclass_id),
		       desc->devnum);
	if (part)
		snprintf(buf + len, size - len, ".%d", part);
}

int devfs_lookup(const char *name, struct blk_desc **descp,
		 struct disk_partition *infop)
{
	struct udevice *dev;
	struct uclass *uc;
	int ret;

	ret = uclass_get(UCLASS_BLK, &uc);
	if (ret)
		return log_msg_ret("dlu", ret);
	uclass_foreach_dev(dev, uc) {
		struct blk_desc *desc = dev_get_uclass_plat(dev);
		char base[30];
		const char *p;
		int part = 0;

		devfs_name(desc, 0, base, sizeof(base));
		if (strncmp(name, base, strlen(base)))
			continue;
		p = name + strlen(base);
		if (*p && *p != '.')
			continue;

		ret = device_probe(dev);
		if (ret)
			return log_msg_ret("dlp", ret);
		*descp = desc;
		if (!*p) {
			ret = part_get_info_whole_disk(desc, infop);
			if (ret)
				return log_msg_ret("dlw", ret);
			return 0;
		}

		/* a partition number in decimal, with no leading zero */
		for (p++; isdigit(*p) && (part || *p != '0'); p++)
			part = part * 10 + *p - '0';
		if (*p || !part || part_get_info(desc, part, infop))
			return log_msg_ret("dlP", -ENOENT);

		return part;
	}

	return log_msg_ret("dln", -ENOENT);
}

int devfs_lookup_path(const char *path, struct blk_desc **descp,
		      struct disk_partition *infop)
{
	char resolved[FILE_MAX_PATH_LEN];
	const char *subpath;
	struct udevice *vfs, *mnt;
	int ret;

	vfs = vfs_root();
	if (!vfs)
		return log_msg_ret("dpv", -ENOTBLK);
	path = vfs_path_resolve(vfs_getcwd(), path, resolved, sizeof(resolved));
	if (!path)
		return log_msg_ret("dpr", -ENAMETOOLONG);
	ret = vfs_find_mount(vfs, path, &mnt, &subpath);
	if (ret)
		return log_msg_ret("dpm", ret);

	/* the directory itself is not a device */
	if (!mnt || vfs_mount_target(mnt)->driver != DM_DRIVER_GET(devfs) ||
	    !*subpath)
		return -ENOTBLK;
	if (strchr(subpath, '/'))
		return log_msg_ret("dps", -ENOENT);

	return devfs_lookup(subpath, descp, infop);
}

/**
 * devfs_rw() - Read from or write to a device file
 *
 * Whole blocks are transferred directly; part of a block uses a buffer, with
 * the block read first when writing, so that the rest of it is kept
 *
 * @dev: File device (UCLASS_FILE)
 * @iter: Iterator for the data
 * @pos: Position in the file
 * @write: true to write, false to read
 * Return: number of bytes transferred, -ENOSPC if writing at or after the end
 *	of the file, -EIO on error
 */
static ssize_t devfs_rw(struct udevice *dev, struct iov_iter *iter, loff_t pos,
			bool write)
{
	struct devfs_file_priv *priv = dev_get_priv(dev);
	struct blk_desc *desc = priv->desc;
	char *buf = iter_iov_ptr(iter);
	ulong blksz = desc->blksz;
	size_t len, done;
	char *bounce = NULL;

	if (pos >= priv->size) {
		if (write && iter_iov_avail(iter))
			return log_msg_ret("dws", -ENOSPC);
		return 0;
	}
	len = min_t(u64, iter_iov_avail(iter), priv->size - pos);

	for (done = 0; done < len;) {
		lbaint_t blk = priv->start + ((pos + done) >> desc->log2blksz);
		uint offset = (pos + done) & (blksz - 1);
		size_t todo = len - done;

		if (!offset && todo >= blksz) {
			lbaint_t cnt = todo >> desc->log2blksz;
			ulong ret;

			if (write)
				ret = blk_dwrite(desc, blk, cnt, buf + done);
			else
				ret = blk_dread(desc, blk, cnt, buf + done);
			if (ret != cnt)
				goto err;
			done += cnt << desc->log2blksz;
		} else {
			size_t part = min_t(size_t, blksz - offset, todo);

			if (!bounce) {
				bounce = malloc_cache_aligned(blksz);
				if (!bounce)
					return log_msg_ret("dwm", -ENOMEM);
			}
			if (blk_dread(desc, blk, 1, bounce) != 1)
				goto err;
			if (write) {
				memcpy(bounce + offset, buf + done, part);
				if (blk_dwrite(desc, blk, 1, bounce) != 1)
					goto err;
			} else {
				memcpy(buf + done, bounce + offset, part);
			}
			done += part;
		}
	}
	free(bounce);
	iter_advance(iter, len);

	return len;
err:
	free(bounce);

	return log_msg_ret("dwe", -EIO);
}

static ssize_t devfs_read_iter(struct udevice *dev, struct iov_iter *iter,
			       loff_t pos)
{
	return devfs_rw(dev, iter, pos, false);
}

static ssize_t devfs_write_iter(struct udevice *dev, struct iov_iter *iter,
				loff_t pos)
{
	return devfs_rw(dev, iter, pos, true);
}

static struct file_ops devfs_file_ops = {
	.read_iter	= devfs_read_iter,
	.write_iter	= devfs_write_iter,
};

U_BOOT_DRIVER(devfs_file) = {
	.name		= "devfs_file",
	.id		= UCLASS_FILE,
	.ops		= &devfs_file_ops,
	.priv_auto	= sizeof(struct devfs_file_priv),
};

static int devfs_dir_open(struct udevice *dev, struct fs_dir_stream *strm)
{
	strm->offset = 0;

	return 0;
}

static int devfs_dir_read(struct udevice *dev, struct fs_dir_stream *strm,
			  struct fs_dirent *dent)
{
	uint idx = strm->offset >> DEVFS_PART_BITS;
	int part = strm->offset & DEVFS_PART_MASK;
	struct udevice *blk;
	struct uclass *uc;
	uint i = 0;
	int ret;

	ret = uclass_get(UCLASS_BLK, &uc);
	if (ret)
		return log_msg_ret("dru", ret);

	/* each block device comes first, followed by its partitions */
	uclass_foreach_dev(blk, uc) {
		struct disk_partition info;
		struct part_driver *drv;
		struct blk_desc *desc;

		if (i++ < idx)
			continue;
		if (device_probe(blk))
			goto next;
		desc = dev_get_uclass_plat(blk);

		if (!part) {
			devfs_name(desc, 0, dent->name, sizeof(dent->name));
			dent->size = (u64)desc->lba << desc->log2blksz;
			goto found;
		}

		drv = part_driver_lookup_type(desc);
		for (; drv && part <= drv->max_entries; part++) {
			if (part_driver_get_info(drv, desc, part, &info))
				continue;
			devfs_name(desc, part, dent->name, sizeof(dent->name));
			dent->size = (u64)info.size << desc->log2blksz;
			goto found;
		}
next:
		idx++;
		part = 0;
	}
	strm->offset = (u64)idx << DEVFS_PART_BITS;

	return -ENOENT;
found:
	dent->type = FS_DT_BLK;
	strm->offset = ((u64)idx << DEVFS_PART_BITS) | (part + 1);

	return 0;
}

static int devfs_dir_close(struct udevice *dev, struct fs_dir_stream *strm)
{
	return 0;
}

/* Look up just the device, rather than probing them all to list them */
static int devfs_dir_stat(struct udevice *dev, const char *leaf,
			  struct fs_dirent *dent)
{
	struct disk_partition info;
	struct blk_desc *desc;
	int ret;

	ret = devfs_lookup(leaf, &desc, &info);
	if (ret < 0)
		return ret;
	strlcpy(dent->name, leaf, sizeof(dent->name));
	dent->type = FS_DT_BLK;
	dent->size = (u64)info.size << desc->log2blksz;

	return 0;
}

static int devfs_dir_open_file(struct udevice *dir, const char *leaf,
			       enum dir_open_flags_t oflags,
			       struct udevice **filp)
{
	struct devfs_file_priv *priv;
	struct disk_partition info;
	struct blk_desc *desc;
	struct udevice *dev;
	u64 size;
	int ret;

	ret = devfs_lookup(leaf, &desc, &info);
	if (ret < 0)
		return log_msg_ret("dol", ret);
	size = (u64)info.size << desc->log2blksz;

	/* writing changes the device in place, since its size is fixed */
	ret = file_add_probe(dir, DM_DRIVER_GET(devfs_file), leaf,
			     min_t(u64, size, SIZE_MAX), oflags, &dev);
	if (ret)
		return log_msg_ret("dof", ret);
	priv = dev_get_priv(dev);
	priv->desc = desc;
	priv->start = info.start;
	priv->size = size;
	*filp = dev;

	return 0;
}

static struct dir_ops devfs_dir_ops = {
	.open		= devfs_dir_open,
	.read		= devfs_dir_read,
	.close		= devfs_dir_close,
	.open_file	= devfs_dir_open_file,
	.stat		= devfs_dir_stat,
};

U_BOOT_DRIVER(devfs_dir) = {
	.name		= "devfs_dir",
	.id		= UCLASS_DIR,
	.ops		= &devfs_dir_ops,
};

static int devfs_bind(struct udevice *dev)
{
	struct fs_plat *plat = dev_get_uclass_plat(dev);

	plat->pseudo = true;

	return 0;
}

static int devfs_mount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);

	if (uc_priv->mounted)
		return log_msg_ret("dfm", -EISCONN);
	uc_priv->mounted = true;

	return 0;
}

static int devfs_unmount(struct udevice *dev)
{
	struct fs_priv *uc_priv = dev_get_uclass_priv(dev);

	if (!uc_priv->mounted)
		return log_msg_ret("dfu", -ENOTCONN);
	uc_priv->mounted = false;

	return 0;
}

static int devfs_lookup_dir(struct udevice *dev, const char *path,
			    struct udevice **dirp)
{
	struct disk_partition info;
	struct blk_desc *desc;
	int ret;

	/* the files are all in the top directory */
	if (*path) {
		ret = devfs_lookup(path, &desc, &info);
		return log_msg_ret("dld", ret < 0 ? -ENOENT : -ENOTDIR);
	}

	ret = dir_add_probe(dev, DM_DRIVER_GET(devfs_dir), path, dirp);
	if (ret)
		return log_msg_ret("dlD", ret);

	return 0;
}

static const struct fs_ops devfs_ops = {
	.mount		= devfs_mount,
	.unmount	= devfs_unmount,
	.lookup_dir	= devfs_lookup_dir,
};

U_BOOT_DRIVER(devfs) = {
	.name		= "devfs",
	.id		= UCLASS_FS,
	.ops		= &devfs_ops,
	.bind		= devfs_bind,
};
