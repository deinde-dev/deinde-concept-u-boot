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

- A VFS root directory at ``/``
- A mount tree where UCLASS_MOUNT devices are children of the directory
  they are mounted on
- Path resolution that walks the mount tree following each component
- Current working directory with ``.`` and ``..`` support
- Filesystem auto-detection from block devices
- Commands for working with files and directories, listed below
- Tab completion for all path arguments
- Boot integration with standard boot (bootflow)


Architecture
------------

The VFS is built on the U-Boot driver model:

UCLASS_MOUNT
    Each mount point is a DM device whose uclass-private data is a
    ``struct vfsmount``. Mount devices are children of the UCLASS_DIR
    device they are mounted on (or the VFS root directory).

VFS root (UCLASS_DIR)
    A special standalone directory device at the top of the mount tree.
    Created automatically by ``vfs_init()``. Has no parent filesystem -
    mount points appear as its children.

The device hierarchy after mounting looks like this::

    dm_root()
    ├── vfs_root         (UCLASS_DIR, created by vfs_init)
    │   └── mount.0      (UCLASS_MOUNT, name="host") → hostfs
    ├── hostfs            (UCLASS_FS, from device tree)
    │   └── hostfs.dir    (UCLASS_DIR)
    │       └── mount.1   (UCLASS_MOUNT, name="data") → ext4_fs.0
    ├── ext4_fs.0         (UCLASS_FS, from fs_mount_blkdev)

Nested mounts are supported: mounting at ``/host/data`` creates a mount
device as a child of the hostfs root DIR.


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

``vfs_find_mount()`` walks the mount tree from the VFS root, checking each
path component for a child mount. When a mount is found, resolution
continues into the mounted filesystem's root directory.

For example, with mounts at ``/host`` and ``/host/data``::

    /host/data/file.txt
    ├── vfs_root → "host" mount → hostfs root DIR
    ├── hostfs root DIR → "data" mount → ext4 root DIR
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
                                                    rename, ln, readlink
ext4l           ``fs/ext4l/fs.c``           yes     mkdir, rmdir, unlink,
                                                    rename, ln, statfs
ext4            ``fs/ext4/fs.c``            [1]_    unlink, ln [1]_
FAT             ``fs/fat/fs.c``             yes     mkdir, rmdir, unlink,
                                                    rename, statfs
ISO 9660        ``fs/isofs/fs.c``           no
CBFS            ``fs/cbfs/vfs.c``           no
virtio-fs       ``drivers/virtio/fs.c``     no
==============  ==========================  ======  ===========================

.. [1] Only with ``CONFIG_EXT4_WRITE``

An operation which a filesystem does not provide fails with ``-ENOSYS``.

Sandbox hostfs gives access to the host's files and is used for testing.
ext4l is the ext4 implementation based on Linux, which follows symbolic
links itself. The ext4 driver uses the original implementation, for
boards which do not use ext4l. virtio-fs accesses a directory which the
host shares with a QEMU guest.

Block-backed drivers are auto-detected by iterating all ``UCLASS_FS``
drivers whose name ends in ``_fs``.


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
``ls``               List directory contents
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
``tree``             Show a directory tree
``df``               Show filesystem usage statistics
``fstypes``          List the supported filesystem types
``fs cp``            Copy a file (cross-filesystem supported)
===================  ================================================

All path-taking commands support tab completion and relative paths. The
``source`` command and the ``-e``, ``-f``, ``-d``, ``-L`` and ``-s``
operators of the ``test`` command also accept VFS paths.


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

Path resolution
~~~~~~~~~~~~~~~

``vfs_find_mount(path, &mnt, &subpath)``
    Walk the mount tree to find the deepest mount covering a path.

``vfs_open_file(path, oflags, &fil)``
    Open a file by VFS path. Returns a UCLASS_FILE device that can
    be read/written with ``file_read_at()`` / ``file_write_at()``.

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
    Enable the VFS layer. Depends on CONFIG_FS and CONFIG_DIR.
    Default ``y`` for sandbox.

CONFIG_CMD_VFS
    Enable VFS commands (mount, ls, cat, etc.) and the ``fs``
    subcommand. Depends on CONFIG_VFS. Default ``y`` for sandbox.

CONFIG_CMD_FS_LEGACY
    Legacy filesystem commands using interface/dev:part syntax.
    Automatically disabled when VFS is enabled.


Boot integration
----------------

When a block-backed filesystem is mounted via VFS, a bootdev is
automatically created for it. The standard boot system (``bootflow
scan``) can then discover boot files (``extlinux/extlinux.conf``,
``boot.scr``, etc.) through existing bootmeths.

The fs bootdev works by exposing its underlying block device and
partition number to the bootmeth, so existing bootmeths (extlinux,
script, EFI) work unchanged.

To include VFS-mounted filesystems in the boot order::

    => mount host 0:0 /boot
    => bootdev order 'fs'
    => bootflow scan -l


Testing
-------

The driver-model tests in ``test/dm/fs.c`` cover the C API and each
command, mostly using sandbox hostfs. Their names start with
``dm_test_vfs_``, or ``dm_test_fs_`` for the uclasses.

The tests in ``test/fs/vfs.c`` and ``test/fs/vfs_iso.c`` run the commands
on ext4, FAT and ISO 9660 images. ``test/py/tests/test_fs/test_vfs.py``
creates the images and runs these tests on each one.

Run the driver-model tests, then the image tests::

    /tmp/b/sandbox/u-boot -T -c "ut dm vfs_*"
    test/py/test.py -B sandbox -k test_vfs
