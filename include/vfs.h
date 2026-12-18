/* SPDX-License-Identifier: GPL-2.0 */
/*
 * Virtual Filesystem layer for U-Boot
 *
 * Provides a unified path namespace with mount points, inspired by the
 * Linux VFS but heavily cut down for U-Boot's needs.
 *
 * Copyright 2026 Simon Glass <sjg@chromium.org>
 */

#ifndef __VFS_H
#define __VFS_H

#include <dir.h>

struct alist;
struct blk_desc;
struct disk_partition;
struct fs_dirent;
struct fs_statfs;
struct getopt_state;
struct udevice;

/**
 * struct vfsmount - A mount point in the VFS
 *
 * This is the UCLASS_MOUNT per-device uclass-private data. All mount
 * devices are children of the VFS root FS device. Each links a mount-point
 * directory to a UCLASS_FS device.
 *
 * @dir: UCLASS_DIR device that is the mount point
 * @target: UCLASS_FS device that is mounted here
 * @owned: true if @target was created for this mount, so is removed when it
 *	is unmounted
 */
struct vfsmount {
	struct udevice *dir;
	struct udevice *target;
	bool owned;
};

/**
 * vfs_init() - Initialise the VFS
 *
 * Creates the VFS root directory device. Normally called automatically
 * via EVT_LAST_STAGE_INIT during boot. May also be called directly in
 * tests after a DM tree reset.
 *
 * Return: 0 if OK, -ve on error
 */
int vfs_init(void);

/**
 * vfs_chdir() - Change the current working directory
 *
 * @path: New directory (absolute or relative to current cwd)
 * Return: 0 if OK, -ve on error
 */
int vfs_chdir(const char *path);

/**
 * vfs_getcwd() - Get the current working directory
 *
 * Return: pointer to the cwd string (static buffer, do not free)
 */
const char *vfs_getcwd(void);

/**
 * vfs_path_resolve() - Resolve a path against a given working directory
 *
 * If @path starts with '/', it is used as an absolute path. Otherwise it
 * is joined with @cwd. In both cases, '.' and '..' components are resolved.
 *
 * @cwd: Current working directory (must be absolute)
 * @path: Input path (absolute or relative), or NULL/empty for cwd
 * @buf: Buffer to write the resolved absolute path
 * @size: Size of @buf
 * Return: pointer to @buf
 */
const char *vfs_path_resolve(const char *cwd, const char *path,
			     char *buf, int size);

/**
 * vfs_root() - Get the VFS root FS device
 *
 * Return: VFS root FS device, or NULL if not initialised
 */
struct udevice *vfs_root(void);

/**
 * vfs_resolve() - Resolve a path to a directory
 *
 * Walks the path, following mount points along the way, then looks up the
 * rest of the path as a directory in the filesystem reached. If the
 * directory does not exist in the VFS root, it is created, so that a
 * filesystem can be mounted on it, though its parent must exist.
 *
 * For "/host", looks up (or creates) "host" in the VFS rootfs.
 * For "/mnt/data", follows the mount at /mnt, then looks up "data"
 * in the mounted filesystem.
 *
 * @vfs: VFS root FS device
 * @path: Absolute path (must start with '/')
 * @dirp: Returns the UCLASS_DIR device for the final component
 * Return: 0 if OK, -ve on error
 */
int vfs_resolve(struct udevice *vfs, const char *path,
		struct udevice **dirp);

/**
 * vfs_mount() - Mount a filesystem at a directory
 *
 * Creates a UCLASS_MOUNT device linking @dir to @fsdev.
 *
 * @vfs: VFS root FS device
 * @dir: UCLASS_DIR device for the mount point
 * @fsdev: UCLASS_FS device to mount
 * Return: 0 if OK, -ve on error
 */
int vfs_mount(struct udevice *vfs, struct udevice *dir, struct udevice *fsdev);

/**
 * vfs_umount() - Unmount a filesystem
 *
 * The filesystem stays mounted if it is mounted somewhere else as well
 *
 * @mnt_dev: UCLASS_MOUNT device to unmount
 * Return: 0 if OK, -EBUSY if another filesystem is mounted within this one,
 *	other -ve on error
 */
int vfs_umount(struct udevice *mnt_dev);

/**
 * vfs_umount_path() - Unmount the filesystem at a path
 *
 * @vfs: VFS root FS device
 * @path: Mount point to remove
 * Return: 0 if OK, -ENOENT if not mounted, other -ve on error
 */
int vfs_umount_path(struct udevice *vfs, const char *path);

/**
 * vfs_umount_all() - Unmount all filesystems
 *
 * Unmounts all mounted filesystems, each one after any which are mounted
 * within it. Returns an error if any unmount fails.
 *
 * Return: 0 if OK, -ve on error
 */
int vfs_umount_all(void);

/**
 * vfs_find_mount() - Find the mount covering a path
 *
 * Walks the mount tree from the VFS root, following mount points for
 * each path component. Returns the deepest mount and the remaining
 * subpath. A path which does not cross a mount point is in the VFS root, so
 * @mntp is set to NULL and @subpathp to the path within the root. Whether
 * anything exists at the path is up to the filesystem which holds it.
 *
 * @vfs: VFS root FS device
 * @path: Absolute path to resolve
 * @mntp: Returns the UCLASS_MOUNT device, or NULL for the VFS root
 * @subpathp: Returns pointer into @path for the remaining path within the
 *	mounted filesystem
 * Return: 0 if OK, -ve on error
 */
int vfs_find_mount(struct udevice *vfs, const char *path,
		   struct udevice **mntp, const char **subpathp);

/**
 * vfs_mount_target() - Get the filesystem which a mount gives access to
 *
 * @mnt: UCLASS_MOUNT device, or NULL for the VFS root
 * Return: UCLASS_FS device: the mounted filesystem, or the VFS root
 */
struct udevice *vfs_mount_target(struct udevice *mnt);

/**
 * vfs_is_mount_point() - Check whether a directory is a mount point
 *
 * @dir: UCLASS_DIR device to check
 * Return: true if this directory has an active mount, false otherwise
 */
bool vfs_is_mount_point(struct udevice *dir);

/**
 * vfs_print_mounts() - Print all current mounts
 */
void vfs_print_mounts(void);

/**
 * struct vfs_dir - A directory which is open for reading its entries
 *
 * This is set up by vfs_opendir() and must be passed to vfs_closedir() when
 * done. Treat it as opaque.
 *
 * @dev: Directory device (UCLASS_DIR)
 * @strm: Stream used to read the entries
 */
struct vfs_dir {
	struct udevice *dev;
	struct fs_dir_stream *strm;
};

/**
 * vfs_opendir() - Open a directory to read its entries
 *
 * @path: Absolute or relative VFS path of the directory
 * @dir: Set up for use with vfs_readdir()
 * Return: 0 if OK, -ENOTDIR if @path is not a directory, other -ve on error
 */
int vfs_opendir(const char *path, struct vfs_dir *dir);

/**
 * vfs_readdir() - Read the next entry in a directory
 *
 * The entries include '.' and '..' if the filesystem provides them
 *
 * @dir: Directory, from vfs_opendir()
 * @dent: Returns the entry
 * Return: 0 if OK, -ENOENT if there are no more entries, other -ve on error
 */
int vfs_readdir(struct vfs_dir *dir, struct fs_dirent *dent);

/**
 * vfs_closedir() - Finish reading a directory
 *
 * @dir: Directory, from vfs_opendir()
 * Return: 0 if OK, -ve on error
 */
int vfs_closedir(struct vfs_dir *dir);

/**
 * vfs_open_file() - Open a file by absolute VFS path
 *
 * Resolves the path through the mount tree, splits into directory and leaf,
 * then opens the file.
 *
 * @path: Absolute VFS path to the file
 * @oflags: Open flags (DIR_O_RDONLY, DIR_O_WRONLY, DIR_O_RDWR)
 * @filp: Returns the UCLASS_FILE device
 * Return: 0 if OK, -ve on error
 */
int vfs_open_file(const char *path, enum dir_open_flags_t oflags,
		  struct udevice **filp);

/**
 * vfs_stat() - Get information about a file or directory
 *
 * Looks up the named entry in its parent directory and fills in a
 * struct fs_dirent with type, size and timestamps. Handles both files
 * and directories. Calls vfs_init() if needed.
 *
 * @path: Absolute or relative VFS path
 * @dent: Returns the directory entry information
 * Return: 0 if OK, -ve on error
 */
int vfs_stat(const char *path, struct fs_dirent *dent);

/**
 * vfs_mkdir() - Create a directory by absolute or relative VFS path
 *
 * @path: Path of the directory to create
 * Return: 0 if OK, -ve on error
 */
int vfs_mkdir(const char *path);

/**
 * vfs_mkdir_parents() - Create a directory and any missing parents
 *
 * It is not an error if the directory exists already
 *
 * @path: Absolute or relative VFS path of the directory to create
 * Return: 0 if OK, -ENOTDIR if part of @path exists and is not a directory,
 * other -ve on error
 */
int vfs_mkdir_parents(const char *path);

/**
 * vfs_rmdir() - Remove an empty directory by absolute or relative VFS path
 *
 * @path: Path of the directory to remove
 * Return: 0 if OK, -ENOSYS if the filesystem does not support this, -ENOTDIR
 * if @path is not a directory, -ENOTEMPTY if it has anything in it, other -ve
 * on error
 */
int vfs_rmdir(const char *path);

/**
 * vfs_unlink() - Delete a file by absolute or relative VFS path
 *
 * @path: Path of the file to delete
 * Return: 0 if OK, -ve on error
 */
int vfs_unlink(const char *path);

/**
 * vfs_unlink_recursive() - Delete a file, or a directory and all it contains
 *
 * This does not follow symbolic links, and refuses to remove the root of a
 * mounted filesystem. If something cannot be removed, it stops there, so
 * part of the tree may be left.
 *
 * @path: Absolute or relative VFS path to delete
 * Return: 0 if OK, -EBUSY if @path is a mount point, other -ve on error
 */
int vfs_unlink_recursive(const char *path);

/**
 * vfs_join() - Join a directory and a name into a new path
 *
 * @dir: Path of the directory
 * @name: Name within the directory
 * Return: allocated path, or NULL if out of memory
 */
char *vfs_join(const char *dir, const char *name);

/**
 * vfs_rename() - Rename or move a file or directory
 *
 * Both paths must be on the same mounted filesystem.
 *
 * @old_path: Current absolute or relative VFS path
 * @new_path: New absolute or relative VFS path
 * Return: 0 if OK, -EXDEV if paths are on different mounts, other -ve on error
 */
/**
 * vfs_ln() - Create a symbolic link
 *
 * @path: Absolute or relative VFS path for the new symlink
 * @target: Target path the symlink points to
 * Return: 0 if OK, -ve on error
 */
int vfs_ln(const char *path, const char *target);

int vfs_rename(const char *old_path, const char *new_path);

/**
 * vfs_readlink() - Read a symbolic link target
 *
 * @path: Absolute or relative VFS path to the symlink
 * @buf: Buffer to receive the target path
 * @size: Size of buffer
 * Return: length of target, or -ve on error
 */
int vfs_readlink(const char *path, char *buf, int size);

/**
 * vfs_automount_add() - Mount something on a directory when it is first used
 *
 * When a path within @path, or @path itself, is next used and nothing is
 * mounted on @path, @cmd is run, with the 'automount_path' environment
 * variable set to @path. It should mount a filesystem there, for example
 * 'usb start; mount usb 0:1 $automount_path'. The command is run again
 * whenever the directory is used with nothing mounted on it.
 *
 * Any command which @path has already is replaced.
 *
 * @path: Absolute or relative VFS path of an existing directory
 * @cmd: Command to run
 * Return: 0 if OK, -ENOTDIR if @path is not a directory, other -ve on error
 */
int vfs_automount_add(const char *path, const char *cmd);

/**
 * vfs_automount_remove() - Stop mounting something on a directory when used
 *
 * @path: Absolute or relative VFS path of the directory
 * Return: 0 if OK, -ENOENT if @path has no automount, other -ve on error
 */
int vfs_automount_remove(const char *path);

/**
 * vfs_automount_print() - Show each directory with an automount command
 */
void vfs_automount_print(void);

/**
 * vfs_statfs() - Get filesystem statistics for a mount point
 *
 * @path: Absolute or relative VFS path (any path within the mount)
 * @stats: Returns filesystem statistics
 * Return: 0 if OK, -ve on error
 */
int vfs_statfs(const char *path, struct fs_statfs *stats);

/**
 * fs_mount_blkdev_auto() - Auto-detect and mount a filesystem from a block
 *	device
 *
 * Tries each UCLASS_FS driver with a "_fs" suffix in turn until one
 * succeeds.
 *
 * @desc: Block device descriptor
 * @part: Partition information
 * @mountpoint: Absolute path to mount at
 * Return: 0 if OK, -ENODEV if no FS type matched, other -ve on error
 */
int fs_mount_blkdev_auto(struct blk_desc *desc, int part_num,
			 struct disk_partition *part, const char *mountpoint);

/**
 * fs_mount_blkdev() - Create and mount a FS device from a block device
 *
 * Uses a naming convention to find the right driver: filesystem type "ext4"
 * maps to driver "ext4_fs". The block device and partition info are stored
 * in the generic struct fs_plat so that any block-backed FS driver can
 * read them.
 *
 * @type: Filesystem type name (e.g. "ext4")
 * @desc: Block device descriptor
 * @part: Partition information
 * @mountpoint: Absolute path to mount at
 * Return: 0 if OK, -ve on error
 */
int fs_mount_blkdev(const char *type, struct blk_desc *desc, int part_num,
		    struct disk_partition *part, const char *mountpoint);

/**
 * fs_mount_nodev() - Create and mount a filesystem which needs no device
 *
 * This is for a filesystem such as ramfs, which keeps its contents somewhere
 * other than a block device. A new filesystem device is created each time and
 * is removed again when it is unmounted.
 *
 * @type: Name of the filesystem driver (e.g. "ramfs")
 * @mountpoint: Path to mount at
 * Return: 0 if OK, -ENOENT if there is no driver of that name, -EINVAL if it
 *	is not a filesystem, -EBUSY if something is mounted there already,
 *	other -ve on error
 */
int fs_mount_nodev(const char *type, const char *mountpoint);

/**
 * vfs_find_blk() - Find the mount of a partition
 *
 * @desc: Block device descriptor
 * @part_num: Partition number, or 0 for the whole device
 * @mntp: Returns the mount device
 * Return: 0 if OK, -ENOENT if the partition is not mounted
 */
int vfs_find_blk(struct blk_desc *desc, int part_num, struct udevice **mntp);

/**
 * vfs_mount_blk() - Mount a partition in its own directory under /mnt
 *
 * The directory is named after the interface, device and partition, such as
 * /mnt/mmc1.2 for partition 2 of MMC device 1, or /mnt/mmc1 for the whole
 * device. If the partition is mounted already, wherever it is, this gives
 * the path of that mount instead.
 *
 * @desc: Block device descriptor
 * @part_num: Partition number, or 0 for the whole device
 * @path: Returns the path of the mount
 * @size: Size of @path
 * Return: 0 if OK, -ENOSPC if @path is too small, -ENODEV if no filesystem
 *	was found, other -ve on error
 */
int vfs_mount_blk(struct blk_desc *desc, int part_num, char *path, int size);

/**
 * vfs_mount_path() - Build the full path for a mount device
 *
 * Walks up the device tree to reconstruct the absolute path, using
 * dir_uc_priv->path from each mount's directory to get the component name.
 *
 * @mnt_dev: UCLASS_MOUNT device
 * @buf: Buffer to write path into
 * @size: Size of buffer
 * Return: 0 if OK, -ve on error
 */
int vfs_mount_path(struct udevice *mnt_dev, char *buf, int size);

/**
 * vfs_read_file() - Read part of a file by VFS path
 *
 * @path: Path of the file
 * @buf: Buffer to read into
 * @pos: Offset within the file to start reading from
 * @size: Number of bytes to read
 * @actualp: Returns the number of bytes read, which is less than @size if
 *	the file ends first
 * Return: 0 if OK, -ENOENT if the file does not exist, other -ve on error
 */
int vfs_read_file(const char *path, void *buf, loff_t pos, long size,
		  long *actualp);

/**
 * vfs_write_file() - Write part of a file by VFS path
 *
 * The file is created if it does not exist. Any data outside the region
 * written is kept.
 *
 * @path: Path of the file
 * @buf: Data to write
 * @pos: Offset within the file to start writing at
 * @size: Number of bytes to write, which may be 0 to just create the file
 * @actualp: Returns the number of bytes written
 * Return: 0 if OK, -ve on error
 */
int vfs_write_file(const char *path, const void *buf, loff_t pos, long size,
		   long *actualp);

/**
 * vfs_print_mounts() - Print all current mounts
 */
void vfs_print_mounts(void);

/**
 * vfs_print_df() - Print filesystem usage for all mounts
 *
 * Prints statfs info for the VFS root, then for each mount which supports it.
 * Mounts that do not support statfs are listed with dashes.
 */
void vfs_print_df(void);

/**
 * do_cp() - Copy a file within the VFS
 *
 * Implements the 'fs cp' subcommand. Defined in cmd/fs_extra.c, declared here
 * so that cmd/vfs.c can reference it.
 *
 * @gs: getopt state, holding the source and destination paths
 * Return: CMD_RET_... value
 */
int do_cp(struct getopt_state *gs);

/**
 * do_vfs_ls() - List a directory, or show a file
 *
 * Implements the 'ls' command and the 'fs ls' subcommand. Defined in
 * cmd/fs.c, declared here so that cmd/vfs.c can reference it.
 *
 * @gs: getopt state, holding the path to list
 * Return: CMD_RET_... value
 */
int do_vfs_ls(struct getopt_state *gs);

/**
 * ls_read_dir() - Read the entries of a directory, sorted by name
 *
 * The '.' and '..' entries are left out. Defined in cmd/fs.c, declared here
 * so that cmd/fs_extra.c can use it.
 *
 * @path: VFS path of the directory
 * @ents: Returns the entries, as an alist of struct fs_dirent, which the
 *	caller must uninit
 * Return: 0 if OK, -ve on error
 */
int ls_read_dir(const char *path, struct alist *ents);

/**
 * do_vfs_cmp() - Compare two files
 *
 * Implements the file form of the 'cmp' command. This prints nothing if the
 * files are the same, otherwise it shows where they first differ.
 *
 * @gs: getopt state, holding the two paths
 * Return: CMD_RET_SUCCESS if the files are the same, else CMD_RET_FAILURE
 */
int do_vfs_cmp(struct getopt_state *gs);

#ifdef CONFIG_AUTO_COMPLETE
/**
 * vfs_complete() - Complete a partial VFS path
 *
 * Suitable for use as (or called from) a U_BOOT_CMD complete callback.
 * Fills @cmdv with matching directory entries.
 *
 * @buf: Scratch buffer (must be at least FILE_MAX_PATH_LEN bytes)
 * @path: Partial path to complete (absolute or relative)
 * @maxv: Maximum number of entries in @cmdv
 * @cmdv: Output array of matching names (NULL-terminated)
 * Return: number of matches
 */
int vfs_complete(char *buf, const char *path, int maxv, char *cmdv[]);

/**
 * vfs_cmd_complete() - Complete callback for commands taking a VFS path
 *
 * Completes the last argument as a VFS path. Can be passed directly to
 * U_BOOT_CMD_COMPLETE.
 */
int vfs_cmd_complete(int argc, char *const argv[], char last_char,
		     int maxv, char *cmdv[]);
#endif

#endif
