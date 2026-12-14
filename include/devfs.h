/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Filesystem which shows each block device, and each partition, as a file
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __DEVFS_H
#define __DEVFS_H

#include <linux/errno.h>

struct blk_desc;
struct disk_partition;

/**
 * devfs_lookup() - Find the block device and partition for a name in devfs
 *
 * A name is the uclass name of the block device followed by its number, such
 * as 'mmc1', which is the whole device, then perhaps a dot and a partition
 * number, such as 'mmc1.2'. The block device is probed if needed.
 *
 * @name: Name to look up, without any directory
 * @descp: Returns the block device
 * @infop: Returns information about the partition, or the whole device if the
 *	name has no partition
 * Return: partition number, 0 for the whole device, -ENOENT if there is no such
 *	device or partition, other -ve on error
 */
int devfs_lookup(const char *name, struct blk_desc **descp,
		 struct disk_partition *infop);

/**
 * devfs_lookup_path() - Find the block device and partition for a VFS path
 *
 * The path must name a file in devfs, such as '/dev/mmc1.2'
 *
 * @path: Absolute path, or a path relative to the current directory
 * @descp: Returns the block device
 * @infop: Returns information about the partition, or the whole device
 * Return: partition number, 0 for the whole device, -ENOTBLK if the path is
 *	not a file in devfs, -ENOENT if there is no such device or partition,
 *	other -ve on error
 */
#if IS_ENABLED(CONFIG_FS_DEVFS)
int devfs_lookup_path(const char *path, struct blk_desc **descp,
		      struct disk_partition *infop);
#else
static inline int devfs_lookup_path(const char *path, struct blk_desc **descp,
				    struct disk_partition *infop)
{
	return -ENOTBLK;
}
#endif

#endif
