/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Copyright (C) 2020 Bootlin
 *
 * Author: Joao Marcos Costa <joaomarcos.costa@bootlin.com>
 *
 * squashfs.h: SquashFS filesystem implementation.
 */

#ifndef _SQFS_H_
#define _SQFS_H_

#include <fs.h>
#include <blk.h>
#include <part.h>
#include <linux/types.h>

int sqfs_opendir(const char *filename, struct fs_dir_stream **dirsp);
int sqfs_readdir(struct fs_dir_stream *dirs, struct fs_dirent **dentp);
int sqfs_probe(struct blk_desc *fs_dev_desc,
	       struct disk_partition *fs_partition);

/**
 * sqfs_select() - Use a partition, if it is not in use already
 *
 * This is like sqfs_probe() but does nothing if the partition is the one in
 * use, so that several SquashFS filesystems can be used in turn without
 * reading the superblock each time.
 *
 * @fs_dev_desc: Block device
 * @fs_partition: Partition information
 * Return: 0 if OK, -ve if the partition does not hold a SquashFS filesystem
 */
int sqfs_select(struct blk_desc *fs_dev_desc,
		struct disk_partition *fs_partition);
int sqfs_read(const char *filename, void *buf, loff_t offset,
	      loff_t len, loff_t *actread);
int sqfs_size(const char *filename, loff_t *size);
int sqfs_exists(const char *filename);

/**
 * sqfs_readlink() - Read the target of a symbolic link
 *
 * @filename: Path to the link
 * @buf: Returns the target, nul-terminated
 * @size: Size of @buf
 * Return: length of the target, -ENOENT if there is no such file, -EINVAL if
 *	it is not a link, -ENAMETOOLONG if @buf is too small
 */
int sqfs_readlink(const char *filename, char *buf, int size);
void sqfs_close(void);
void sqfs_closedir(struct fs_dir_stream *dirs);

#endif /* SQFS_H  */
