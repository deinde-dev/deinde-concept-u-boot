/* SPDX-License-Identifier: GPL-2.0 */
#ifndef _EROFS_H_
#define _EROFS_H_

struct blk_desc;
struct disk_partition;
struct fs_dirent;
struct fs_dir_stream;

int erofs_opendir(const char *filename, struct fs_dir_stream **dirsp);
int erofs_readdir(struct fs_dir_stream *dirs, struct fs_dirent **dentp);
int erofs_probe(struct blk_desc *fs_dev_desc,
		struct disk_partition *fs_partition);

/**
 * erofs_select() - Use a partition, if it is not in use already
 *
 * This is like erofs_probe() but does nothing if the partition is the one in
 * use, so that several EROFS filesystems can be used in turn without reading
 * the superblock each time.
 *
 * @fs_dev_desc: Block device
 * @fs_partition: Partition information
 * Return: 0 if OK, -ve if the partition does not hold an EROFS filesystem
 */
int erofs_select(struct blk_desc *fs_dev_desc,
		 struct disk_partition *fs_partition);
int erofs_read(const char *filename, void *buf, loff_t offset,
	       loff_t len, loff_t *actread);
int erofs_size(const char *filename, loff_t *size);
int erofs_exists(const char *filename);

/**
 * erofs_readlink() - Read the target of a symbolic link
 *
 * @filename: Path to the link
 * @buf: Returns the target, nul-terminated
 * @size: Size of @buf
 * Return: length of the target, -ENOENT if there is no such file, -EINVAL if
 *	it is not a link, -ENAMETOOLONG if @buf is too small
 */
int erofs_readlink(const char *filename, char *buf, int size);
void erofs_close(void);
void erofs_closedir(struct fs_dir_stream *dirs);
int erofs_uuid(char *uuid_str);

#endif /* _EROFS_H */
