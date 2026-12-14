.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mount (command)

mount command
=============

Synopsis
--------

::

    mount [<dev> <mountpoint>]
    mount <iface> <dev:part> <mountpoint>
    mount <iface> <dev:part>
    mount -t <type> <iface> <dev:part> <mountpoint>
    mount -t <type> <mountpoint>
    mount [-t <type>] <device> [<mountpoint>]
    mount -a

Description
-----------

The mount command attaches a filesystem to the VFS namespace at the given
mount point. On first use the VFS is automatically initialised with a
root filesystem at ``/``, held in memory, with the block devices in
``/dev`` if CONFIG_FS_DEVFS is enabled.

Without arguments, lists all current mounts showing the mount point and
the name of the UCLASS_FS device.

With two arguments, mounts the named UCLASS_FS device at *mountpoint*.

With three arguments, auto-detects the filesystem type on the block
device and mounts it. Each registered VFS filesystem driver is tried in
turn until one succeeds.

With a block device but no mount point, mounts it in a directory of its
own under ``/mnt``, named after the interface, device and partition, and
prints the path. For example, partition 2 of MMC device 1 is mounted at
``/mnt/mmc1.2`` and the whole of USB device 0 at ``/mnt/usb0``. If the
partition is mounted already, the command prints where.

With ``-t``, specifies the filesystem type explicitly instead of
auto-detecting.

With ``-t`` and only a mount point, creates a new filesystem which needs
no device, such as ``ramfs``, and mounts it. Each one is separate, and
its contents are lost when it is unmounted.

A block device can also be given by its path in ``/dev``, such as
``/dev/mmc1.2`` for partition 2 of MMC device 1; see :doc:`/develop/vfs`.
With no mount point it is mounted under ``/mnt`` as above, with the path
printed. With a mount point, the type can be given with ``-t``. Since a
device is recognised by its path, the argument must contain a ``/``, so
from within ``/dev`` the device can be given as ``./mmc1.2``.

A filesystem mounted from a block device gets a device of its own, named
after the driver and numbered in the order the filesystems are mounted,
so the first ext4 image mounted in a session appears as ``ext4_fs.0``.
Unmounting removes the device again.

With ``-a``, mounts each filesystem named in the ``fstab`` environment
variable. The variable holds a list of entries separated by ``;``, each
of them the arguments of a mount command, so
``hostfs /host; host 0:0 /mnt`` mounts the host filesystem at ``/host``
and the first partition of host device 0 at ``/mnt``.

The ``mount`` command is also available as ``fs mount``; see :doc:`fs`.

dev
    name of a UCLASS_FS device (e.g. ``hostfs`` for the sandbox host
    filesystem)

mountpoint
    absolute path where the filesystem should appear (must start with
    ``/``)

iface
    block device interface (e.g. ``host``, ``mmc``, ``scsi``)

dev\:part
    device and partition number (e.g. ``0:0``, ``0:1``)

device
    path of a block device or partition in ``/dev`` (e.g. ``/dev/mmc1``,
    ``/dev/mmc1.2``)

type
    filesystem type (e.g. ``ext4``, ``fat``), or the name of the driver
    for a filesystem which needs no device (e.g. ``ramfs``)

Example
-------

Mount the sandbox host filesystem, then list the mounts::

    => mount hostfs /host
    => mount
    /dev                 devfs
    /host                hostfs

Auto-detect a filesystem on a block device, here an ext4 image attached
to sandbox's host device::

    => host bind 0 ext4.img
    => mount host 0:0 /mnt
    => mount
    /dev                 devfs
    /host                hostfs
    /mnt                 ext4_fs.0
    => ls /mnt
    Kbuild         lost+found/    testing

Mount the first partition of MMC device 1 in a directory of its own::

    => mount mmc 1:1
    /mnt/mmc1.1
    => ls /mnt/mmc1.1
    dtb-5.3.7-301.fc31.armv7hl/
    extlinux/
    initramfs-5.3.7-301.fc31.armv7hl.img
    vmlinuz-5.3.7-301.fc31.armv7hl

The same, given the partition's path in ``/dev``, then mounted at
``/boot`` instead::

    => mount /dev/mmc1.1
    /mnt/mmc1.1
    => umount /dev/mmc1.1
    => mount /dev/mmc1.1 /boot

Mount the same image a second time, with its type given::

    => mount -t ext4 host 0:0 /data
    => mount
    /dev                 devfs
    /host                hostfs
    /mnt                 ext4_fs.0
    /data                ext4_fs.1

Mount a new ramfs, which holds its files in memory::

    => mount -t ramfs /scratch
    => mount
    /dev                 devfs
    /host                hostfs
    /mnt                 ext4_fs.0
    /data                ext4_fs.1
    /scratch             ramfs.0

Mount everything listed in ``fstab``::

    => setenv fstab 'hostfs /host; host 0:0 /mnt'
    => mount -a
    => mount
    /dev                 devfs
    /host                hostfs
    /mnt                 ext4_fs.2

A mount point which is in use, or a device which is not there, is
reported along with the error number::

    => mount hostfs /host
    mount failed: -16: Device or resource busy
    => mount nodev /other
    mount failed: -19: No such device

Configuration
-------------

The mount command is available when CONFIG_CMD_VFS=y.

Return value
------------

The return value $? is set to 0 (true) if the mount succeeded or the
mount list was printed, 1 (false) otherwise.

See also
--------

* :doc:`umount<umount>` for detaching a filesystem which this command
  has attached
* :doc:`automount<automount>` for running this command when a directory
  is first used
* :doc:`df<df>` for the space used and free in each mount
* :doc:`ls<ls>` for listing a directory of a mounted filesystem
* :doc:`cat<cat>` for printing a file of one
* :doc:`cd<cd>` for changing into one, so that later paths can be
  relative
* :doc:`fs<fs>` for mounting, unmounting, listing and copying under a
  single command
* :doc:`source<source>` for running a script held in a file of one
