/* SPDX-License-Identifier: GPL-2.0+ */
/*
 * Filesystem held in memory
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __RAMFS_H
#define __RAMFS_H

#include <abuf.h>
#include <linux/list.h>
#include <linux/types.h>

struct fs_statfs;
struct udevice;

/**
 * struct ramfs_node - A file, directory or symbolic link in a ramfs
 *
 * @name: Name of the node within its directory ("" for the root)
 * @type: Type of node (FS_DT_DIR, FS_DT_REG or FS_DT_LNK)
 * @parent: Directory which holds this node (the root is its own parent)
 * @sibling: Link in the parent's list of children
 * @children: Nodes within this directory (FS_DT_DIR only)
 * @buf: Contents of the file, or the nul-terminated target of the link. The
 *	size of the buffer is the space allocated, which may be more than @size
 * @size: Number of bytes in the file or the target
 * @open_count: Number of file devices which have this node open
 */
struct ramfs_node {
	char *name;
	uint type;
	struct ramfs_node *parent;
	struct list_head sibling;
	struct list_head children;
	struct abuf buf;
	size_t size;
	int open_count;
};

/**
 * struct ramfs - A filesystem held in memory
 *
 * @root: Root directory
 * @used: Number of bytes held in files and links
 */
struct ramfs {
	struct ramfs_node root;
	size_t used;
};

/**
 * ramfs_init() - Set up an empty ramfs
 *
 * @rfs: ramfs to set up
 */
void ramfs_init(struct ramfs *rfs);

/**
 * ramfs_free() - Free everything held by a ramfs
 *
 * The ramfs is left empty, ready for use again
 *
 * @rfs: ramfs to free
 */
void ramfs_free(struct ramfs *rfs);

/**
 * ramfs_lookup() - Look up a node by its path
 *
 * Symbolic links are followed along the way. An absolute target is relative to
 * the root of the ramfs.
 *
 * @rfs: ramfs to search
 * @path: Path within the ramfs, "" for the root
 * @follow: true to follow a symbolic link in the last component too
 * @nodep: Returns the node
 * Return: 0 if OK, -ENOENT if not found, -ENOTDIR if a component other than
 *	the last is not a directory, -ELOOP if there are too many links
 */
int ramfs_lookup(struct ramfs *rfs, const char *path, bool follow,
		 struct ramfs_node **nodep);

/**
 * ramfs_lookup_dir() - Look up a directory and create a device for it
 *
 * This is for use by the lookup_dir() method of a filesystem driver which
 * holds a ramfs
 *
 * @dev: Filesystem device
 * @rfs: ramfs within @dev
 * @path: Path within the ramfs, "" for the root
 * @dirp: Returns the new UCLASS_DIR device
 * Return: 0 if OK, -ENOENT if not found, -ENOTDIR if not a directory, other
 *	-ve on error
 */
int ramfs_lookup_dir(struct udevice *dev, struct ramfs *rfs, const char *path,
		     struct udevice **dirp);

/**
 * ramfs_mkdir() - Create a directory
 *
 * @rfs: ramfs to update
 * @path: Path of the new directory
 * Return: 0 if OK, -EEXIST if something is already there, other -ve on error
 */
int ramfs_mkdir(struct ramfs *rfs, const char *path);

/**
 * ramfs_rmdir() - Remove an empty directory
 *
 * @rfs: ramfs to update
 * @path: Path of the directory
 * Return: 0 if OK, -ENOTDIR if not a directory, -ENOTEMPTY if it has
 *	anything in it, -EBUSY for the root, other -ve on error
 */
int ramfs_rmdir(struct ramfs *rfs, const char *path);

/**
 * ramfs_unlink() - Remove a file or symbolic link
 *
 * @rfs: ramfs to update
 * @path: Path of the file
 * Return: 0 if OK, -EISDIR for a directory, -EBUSY if the file is open, other
 *	-ve on error
 */
int ramfs_unlink(struct ramfs *rfs, const char *path);

/**
 * ramfs_rename() - Rename or move a file, directory or link
 *
 * Anything at @new_path is replaced, if it is the same type of node and, for a
 * directory, is empty
 *
 * @rfs: ramfs to update
 * @old_path: Current path
 * @new_path: New path
 * Return: 0 if OK, -EINVAL to move a directory within itself, other -ve on
 *	error
 */
int ramfs_rename(struct ramfs *rfs, const char *old_path,
		 const char *new_path);

/**
 * ramfs_ln() - Create a symbolic link
 *
 * @rfs: ramfs to update
 * @path: Path of the new link
 * @target: Target of the link, stored as given
 * Return: 0 if OK, -EEXIST if something is already there, other -ve on error
 */
int ramfs_ln(struct ramfs *rfs, const char *path, const char *target);

/**
 * ramfs_readlink() - Read the target of a symbolic link
 *
 * @rfs: ramfs to search
 * @path: Path of the link
 * @buf: Buffer for the target, which is nul-terminated
 * @size: Size of @buf
 * Return: length of the target, -EINVAL if not a link, other -ve on error
 */
int ramfs_readlink(struct ramfs *rfs, const char *path, char *buf, int size);

/**
 * ramfs_statfs() - Get the usage of a ramfs
 *
 * The space used is the size of the files and links. The total adds the space
 * which is free in the heap, since that is all that limits the ramfs.
 *
 * @rfs: ramfs to check
 * @stats: Returns the usage, in blocks of 1KiB
 * Return: 0 if OK
 */
int ramfs_statfs(struct ramfs *rfs, struct fs_statfs *stats);

#endif
