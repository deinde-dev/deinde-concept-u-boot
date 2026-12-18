.. SPDX-License-Identifier: GPL-2.0+

Virtual Filesystem (VFS)
========================

Overview
--------

The VFS provides a unified path namespace for U-Boot, allowing multiple
filesystems to be mounted at different paths and accessed through a single
interface. It is inspired by the Linux VFS but heavily simplified for
U-Boot's needs.

Without the VFS, each filesystem device (UCLASS_FS) is accessed
independently using the legacy ``<interface> <dev:part>`` syntax. The VFS
adds:

- A root directory at ``/``, held in memory, where files, directories and
  symbolic links can be created as well as the directories which other
  filesystems are mounted on
- A mount table which records the directory each filesystem is mounted
  on, at any depth
- Path resolution that walks the mount table following each component
- Current working directory with ``.`` and ``..`` support
- Filesystem auto-detection from block devices
- A filesystem held in memory (ramfs), which can also be mounted anywhere
- The block devices and their partitions as files in ``/dev``
- Directories which have a filesystem mounted when first used (automount)
- Commands for working with files and directories, listed below
- Tab completion for all path arguments
- Boot integration with standard boot (bootflow)


Architecture
------------

The VFS is built on the U-Boot driver model:

VFS root (UCLASS_FS, ``vfs_rootfs``)
    The filesystem at ``/``, created automatically by ``vfs_init()``. It
    holds a ramfs, so it can hold files and directories of its own, and
    keeps the current working directory.

UCLASS_MOUNT
    Each mount is a DM device whose uclass-private data is a
    ``struct vfsmount``, which records the directory (a UCLASS_DIR device
    in the filesystem holding the mount point) and the filesystem mounted
    on it. Mount devices are children of the VFS root.

The device hierarchy after mounting hostfs at ``/host`` and an ext4
partition at ``/host/data`` looks like this, with devfs on ``/dev`` as
well::

    dm_root()
    ├── vfs_rootfs        (UCLASS_FS, created by vfs_init)
    │   ├── vfs_rootfs.dir (UCLASS_DIR, "dev" in the root)
    │   ├── vfs_rootfs.dir (UCLASS_DIR, "host" in the root)
    │   ├── mount.0       (UCLASS_MOUNT) vfs_rootfs.dir → devfs
    │   ├── mount.1       (UCLASS_MOUNT) vfs_rootfs.dir → hostfs
    │   └── mount.2       (UCLASS_MOUNT) hostfs.dir → ext4_fs.0
    ├── devfs             (UCLASS_FS, created by vfs_init)
    ├── hostfs            (UCLASS_FS, from device tree)
    │   └── hostfs.dir    (UCLASS_DIR, "data" in hostfs)
    └── ext4_fs.0         (UCLASS_FS, from fs_mount_blkdev)

A mount point in the root is created when something is mounted on a path
which does not exist, and stays after the filesystem is unmounted, as
with Linux. A filesystem device which ``mount`` created for a block
device, or for a filesystem such as ramfs which needs no device, is
removed when it is unmounted. A filesystem cannot be unmounted while
another is mounted within it.


Linux naming
~~~~~~~~~~~~

Where practical, Linux VFS names are reused:

=========================  ==========================================
Linux                      U-Boot
=========================  ==========================================
``struct vfsmount``        ``struct vfsmount`` (UCLASS_MOUNT uc priv)
``struct mount``           ``struct udevice`` (UCLASS_MOUNT)
``struct super_block``     ``struct udevice`` (UCLASS_FS)
``vfs_kern_mount()``       ``vfs_mount()``
``init_mount_tree()``      ``vfs_init()``
=========================  ==========================================


Path resolution
~~~~~~~~~~~~~~~

``vfs_find_mount()`` walks a path from the VFS root a component at a time,
using the mount table to find a mount on each directory, and crosses into
the mounted filesystem when it finds one. A path which crosses no mount is
in the root itself, so the mount is NULL and the root filesystem holds the
rest of the path. ``vfs_mount_target()`` gives the filesystem for a mount,
or the root when there is none.

For example, with mounts at ``/host`` and ``/host/data``::

    /host/data/file.txt
    ├── root → "host" mount → hostfs
    ├── hostfs → "data" mount → ext4
    └── "file.txt" → resolved within ext4

Relative paths are resolved against the current working directory.
``.`` and ``..`` components are canonicalised before resolution.


Filesystem drivers
~~~~~~~~~~~~~~~~~~

These filesystems can be mounted in the VFS:

==============  ==========================  ======  ===========================
Filesystem      Driver                      Write   Other operations
==============  ==========================  ======  ===========================
Sandbox hostfs  ``fs/sandbox/sandboxfs.c``  yes     mkdir, rmdir, unlink,
                                                    rename, ln, readlink,
                                                    statfs
ramfs           ``fs/ramfs/ramfs.c``        yes     mkdir, rmdir, unlink,
                                                    rename, ln, readlink,
                                                    statfs
ext4l           ``fs/ext4l/fs.c``           yes     mkdir, rmdir, unlink,
                                                    rename, ln, readlink,
                                                    statfs
ext4            ``fs/ext4/fs.c``            [1]_    unlink, ln [1]_
FAT             ``fs/fat/fs.c``             yes     mkdir, rmdir, unlink,
                                                    rename, statfs
ISO 9660        ``fs/isofs/fs.c``           no
SquashFS        ``fs/squashfs/vfs.c``       no      readlink
EROFS           ``fs/erofs/vfs.c``          no      readlink
devfs           ``fs/devfs.c``              yes
CBFS            ``fs/cbfs/vfs.c``           no
virtio-fs       ``drivers/virtio/fs.c``     no
==============  ==========================  ======  ===========================

.. [1] Only with ``CONFIG_EXT4_WRITE``

An operation which a filesystem does not provide fails with ``-ENOSYS``.

Sandbox hostfs gives access to the host's files and is used for testing.
devfs shows the block devices; see `Devices in /dev`_.
ramfs holds its files in memory, so they are lost on reset; the VFS root
uses the same code, declared in ``include/ramfs.h``. Its statfs reports the
space used by files and links, with the spare heap as the space free.
ext4l is the ext4 implementation based on Linux, which follows symbolic
links itself. The ext4 driver uses the original implementation, for
boards which do not use ext4l. virtio-fs accesses a directory which the
host shares with a QEMU guest.

Block-backed drivers are auto-detected by iterating all ``UCLASS_FS``
drivers whose name ends in ``_fs``.

The FAT, original ext4, SquashFS and EROFS code work on one partition at a
time, so their drivers switch that code over to the partition of the
filesystem being used, with ``fat_select()``, ``ext4fs_select()``,
``sqfs_select()`` and ``erofs_select()``. This lets several filesystems of
the same type be mounted at once.


Commands
--------

When ``CONFIG_CMD_VFS`` is enabled, the following commands are available.
They replace the legacy commands (which remain available via
``CONFIG_CMD_FS_LEGACY`` for boards without VFS).

===================  ================================================
Command              Description
===================  ================================================
``mount``            List mounts, or mount a filesystem
``umount``           Unmount a filesystem (``-a`` for all)
``ls``               List directory contents (``-l`` long, ``-R`` recursive)
``cd``               Change working directory
``pwd``              Print working directory
``cat``              Print file contents
``load``             Load file into memory
``save``             Save memory to file
``size``             Get file size (sets ``$filesize``)
``stat``             Show file/directory metadata
``mkdir``            Create directories (``-p`` for missing parents)
``rmdir``            Remove empty directories
``rm``               Delete files (``-r`` for directories too)
``mv``               Rename/move a file or directory
``ln``               Create a symbolic link
``readlink``         Show the target of a symbolic link
``tree``             Show a directory tree
``df``               Show filesystem usage statistics
``fstypes``          List the supported filesystem types
``cp``               Copy files (``-r`` for directories), given paths
``cmp``              Compare two files, given paths
``basename``         Show the last component of a path
``dirname``          Show the directory part of a path
``fs cp``            Copy files, as ``cp`` does with paths
``automount``        Mount a filesystem on a directory when first used
===================  ================================================

The ``stat``, ``readlink``, ``tree``, ``df``, ``basename`` and ``dirname``
commands need ``CONFIG_CMD_VFS_EXTRA`` as well, as do ``fs cp`` and the forms
of ``cp`` and ``cmp`` which work on files.

The ``cp`` and ``cmp`` commands work on memory when all their arguments are
hexadecimal numbers, as they always have, and on files otherwise.

All path-taking commands support tab completion and relative paths. The
``source`` command and the ``-e``, ``-f``, ``-d``, ``-L`` and ``-s``
operators of the ``test`` command also accept VFS paths.


Devices in /dev
---------------

When ``CONFIG_FS_DEVFS`` is enabled, ``vfs_init()`` mounts devfs on
``/dev``. This has a file for each block device and for each partition on
it, named after the device in the same way as the directories under
``/mnt``: ``mmc1`` is the whole of MMC device 1 and ``mmc1.2`` is its
second partition. The partition numbers are the same as in the
``mmc 1:2`` form.

The files can be used with the usual commands. They can be read and
written anywhere, although a write cannot go past the end of the device
or partition, so does not change its size::

    => ls -l /dev
    b    1048576 mmc0
    b   20971520 mmc1
    b   18874368 mmc1.1
    b    1048576 mmc1.2
    b    1048576 mmc2
    => save 1000 /data.bin 1000
    4096 bytes written
    => cp /data.bin /dev/mmc1.2
    4096 bytes copied
    => load 2000 /dev/mmc1.2 1000
    4096 bytes read
    => mount /dev/mmc1.1
    /mnt/mmc1.1

Listing ``/dev`` probes each block device, in order to find its
partitions, but looking up a single file probes only its device. A block
device which fails to probe, such as an empty SD-card slot, is left out.

devfs is a pseudo filesystem, so it has no bootdev, and ``umount -a``
leaves it mounted, as on Linux.


Automount
---------

When ``CONFIG_VFS_AUTOMOUNT`` is enabled, a directory can have a command
which is run to mount a filesystem on it, when a path in the directory
is used and nothing is mounted there. The command finds the directory in
the ``automount_path`` environment variable::

    => automount -d /mnt/usb 'usb start && mount usb 0:1 $automount_path'
    => ls /mnt/usb

The check is made where a path is resolved to a filesystem, before it is
looked up. It is not made for the paths which the command itself uses,
nor by ``mount``, which would otherwise run the command for the directory
it is about to mount on. See :doc:`/usage/cmd/automount` for the details.


API
---

All functions are declared in ``include/vfs.h``.

Initialisation and mounting
~~~~~~~~~~~~~~~~~~~~~~~~~~~

``vfs_init()``
    Initialise the VFS. Creates the root directory device. Safe to call
    multiple times.

``vfs_resolve(vfs, path, &dir)``
    Look up the directory for a path, following mounts. A directory in
    the VFS root is created if needed, so that something can be mounted
    on it.

``vfs_mount(vfs, dir, fsdev)``
    Mount a UCLASS_FS device on a directory. Creates a UCLASS_MOUNT device
    as a child of the directory.

``vfs_umount(mnt_dev)``, ``vfs_umount_path(vfs, path)``
    Unmount a filesystem, given its mount device or its path.

``vfs_umount_all()``
    Unmount all filesystems.

``fs_mount_blkdev(type, desc, part_num, part, mountpoint)``
    Create and mount a block-backed FS device with explicit type.

``fs_mount_blkdev_auto(desc, part_num, part, mountpoint)``
    Auto-detect filesystem type and mount.

``fs_mount_nodev(type, mountpoint)``
    Create and mount a filesystem which needs no device, such as ramfs.

``vfs_mount_blk(desc, part_num, path, size)``
    Mount a partition in a directory of its own under ``/mnt``, such as
    ``/mnt/mmc1.2``, or give the path where it is mounted already.

``vfs_find_blk(desc, part_num, &mnt)``
    Find the mount of a partition.

``vfs_mount_path(mnt, buf, size)``
    Give the path at which a filesystem is mounted.

``vfs_automount_add(path, cmd)``, ``vfs_automount_remove(path)``
    Attach a command to a directory, to mount something on it when it is
    first used, or remove the command.

``vfs_automount_print()``
    Show each directory with a command, and the command.

``devfs_lookup(name, &desc, &info)``, ``devfs_lookup_path(path, &desc, &info)``
    Find the block device and partition for a name in ``/dev``, or for a
    path to one. Declared in ``include/devfs.h``.

Path resolution
~~~~~~~~~~~~~~~

``vfs_find_mount(path, &mnt, &subpath)``
    Walk the mount table to find the deepest mount covering a path, or
    NULL if the path is in the root.

``vfs_mount_target(mnt)``
    Get the filesystem for a mount, or the root if ``mnt`` is NULL.

``vfs_open_file(path, oflags, &fil)``
    Open a file by VFS path. Returns a UCLASS_FILE device that can
    be read/written with ``file_read_at()`` / ``file_write_at()``.

``vfs_read_file(path, buf, pos, size, &actual)``
    Read part of a file by VFS path, opening and closing it.

``vfs_stat(path, &dent)``
    Get file/directory metadata.

``vfs_readlink(path, buf, size)``
    Read a symbolic link target.

Directory and working directory
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

``vfs_ls(path)``
    List directory contents including child mount points.

``vfs_opendir(path, &dir)``, ``vfs_readdir(&dir, &dent)``, ``vfs_closedir(&dir)``
    Read the entries of a directory one at a time.

``vfs_chdir(path)``
    Change the current working directory.

``vfs_getcwd()``
    Get the current working directory.

``vfs_mkdir(path)``
    Create a directory.

``vfs_mkdir_parents(path)``
    Create a directory, along with any parents which are missing.

``vfs_rmdir(path)``
    Remove an empty directory.

``vfs_unlink(path)``
    Delete a file.

``vfs_unlink_recursive(path)``
    Delete a file, or a directory and everything in it.

``vfs_ln(path, target)``
    Create a symbolic link at ``path``. The target is stored as given.

``vfs_rename(old, new)``
    Rename/move (must be on same mount).

``vfs_statfs(path, &stats)``
    Get filesystem usage statistics.


Configuration
-------------

CONFIG_VFS
    Enable the VFS layer. Depends on CONFIG_FS, CONFIG_DIR and CONFIG_FILE,
    and selects CONFIG_FS_RAMFS for the root. Sandbox enables it, and it
    is enabled by default on the Arm and x86 QEMU boards.

CONFIG_FS_RAMFS
    The filesystem held in memory, used for the root and available to
    mount with ``mount -t ramfs <path>``.

CONFIG_FS_DEVFS
    The block devices and their partitions as files in ``/dev``. It is
    enabled by default on sandbox and the Arm and x86 QEMU boards.

CONFIG_VFS_AUTOMOUNT
    Mount a filesystem on a directory when it is first used. It is
    enabled by default on sandbox and the Arm and x86 QEMU boards, along
    with the ``automount`` command (CONFIG_CMD_AUTOMOUNT).

CONFIG_CMD_VFS
    Enable VFS commands (mount, ls, cat, etc.) and the ``fs``
    subcommand. Depends on CONFIG_VFS, and is enabled along with it.

CONFIG_CMD_VFS_EXTRA
    Enable the commands which are less often needed: ``stat``,
    ``readlink``, ``tree``, ``df``, ``basename``, ``dirname``, ``fs cp``
    and the file forms of ``cp`` and ``cmp``. Depends on CONFIG_CMD_VFS.
    Sandbox enables it.

CONFIG_CMD_FS_LEGACY
    Legacy filesystem commands using interface/dev:part syntax.
    Automatically disabled when VFS is enabled, although the VFS forms of
    ``ls``, ``load``, ``save`` and ``size`` still accept that syntax.


Boot integration
----------------

When the VFS is enabled, standard boot mounts each partition which it
scans in a directory of its own under ``/mnt``, such as ``/mnt/mmc1.1``,
using ``vfs_mount_blk()``, and the bootmeths read files through the VFS.
The partitions stay mounted after the scan, so their files can be seen
with ``ls``, and the ``mount`` command uses the same directories::

    => bootflow scan
    => mount
    /dev                 devfs
    /mnt/mmc1.1          fat_fs.0
    => ls /mnt/mmc1.1/extlinux
    extlinux.conf

Standard boot also sets up the legacy filesystem layer, for bootmeths
which use it directly. A partition which the VFS cannot mount, such as
one with a filesystem which has no VFS driver, is read through that
layer instead.

The EFI file protocol, which EFI applications such as GRUB and shim use to
read files, works the same way. When the partition is mounted, wherever that
is, it uses the VFS. Otherwise it uses the legacy filesystem layer. It does
not mount partitions itself, but standard boot has normally mounted the one
holding the EFI application by the time it runs.

Each filesystem which has no block device, other than the VFS root, has a
bootdev of its own, so that ``bootflow scan`` can look at it. These find
nothing for now, since the bootmeths read files only from a partition. A
filesystem on a block device is found through the bootdev of the block
device.


Testing
-------

The driver-model tests in ``test/dm/fs.c`` cover the C API and each
command, mostly using sandbox hostfs. Their names start with
``dm_test_vfs_``, or ``dm_test_fs_`` for the uclasses. Those for devfs,
in ``test/dm/devfs.c``, start with ``dm_test_devfs_``.

The tests in ``test/fs/vfs.c`` run the commands on ext4 and FAT images.
Those in ``test/fs/vfs_ro.c`` only read, so they run on ISO 9660,
SquashFS and EROFS images, which are read-only.
``test/py/tests/test_fs/test_vfs.py`` creates the images and runs these
tests on each one.

Run the driver-model tests, then the image tests::

    /tmp/b/sandbox/u-boot -T -c "ut dm vfs_*"
    test/py/test.py -B sandbox -k test_vfs
