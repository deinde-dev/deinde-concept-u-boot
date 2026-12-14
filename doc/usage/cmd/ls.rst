.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ls (command)

ls command
==========

Synopsis
--------

::

    ls [-lR] [<path>...]
    ls <interface> [<dev[:part]> [directory]]

Description
-----------

The ls command lists the contents of a directory.

VFS form
~~~~~~~~

When the VFS is enabled, the first form is used. The names of the
entries are shown in columns, sorted alphabetically, with each directory
ending in ``/`` and each symbolic link in ``@``. The ``.`` and ``..``
entries are not shown. If no path is given, the current working
directory is listed. If the path is a file rather than a directory, the
path is shown. With more than one path, each is listed in turn, with the
path of each directory shown before its listing. A path which cannot be
listed is reported and the others are still listed.

-l
    Show each entry on a line of its own: its type (``d`` for a
    directory, ``l`` for a symbolic link, ``b`` for a block device in
    ``/dev`` and ``-`` for a file), its size in bytes and its name,
    followed by ``->`` and the target for a link.

-R
    List each directory within the directory, and each directory within
    those, and so on, showing the path of each directory before its
    listing. Symbolic links are not followed.

path
    absolute or relative path to list (default: current working directory)

The filesystem must be mounted first using ``mount``.

The ``ls`` command is also available as ``fs ls``; see :doc:`fs`.

Legacy form
~~~~~~~~~~~

The second form accesses a block device directly without mounting. With
the VFS enabled, the command uses this form when it starts with the name
of an interface and a device, such as ``mmc 0:1``, or with the name of a
filesystem which has no device and what it takes instead, such as
``sandbox -`` or ``9p rootfs``; the device cannot be left out then.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number. With no partition given, partition 1 is used, or the
    whole device if it has no partition table. A partition of 0 means the
    whole device and *auto* means the first bootable partition.

directory
    directory to list, within the filesystem (default /)

part is a hexadecimal number.

Each entry of the listing shows a file's size, or nothing for a directory,
whose name then ends in a slash. The listing ends with a count of each.
Entries arrive in the order the filesystem holds them, which need not be
alphabetical, and nothing is printed when a directory cannot be read.

Example
-------

VFS::

    => mount host 0:0 /mnt
    => ls /mnt
    Kbuild         lost+found/    testing
    => ls /mnt/Kbuild
    /mnt/Kbuild
    => ln Kbuild /mnt/link
    => ls -l /mnt
    -        913 Kbuild
    l          6 link -> Kbuild
    d      16384 lost+found
    -       4096 testing
    => ls -R /mnt
    /mnt:
    Kbuild         link@          lost+found/    testing
    /mnt/lost+found:

Legacy, here with a FAT image attached to sandbox's host device::

    => host bind 0 fat.img
    => ls host 0
                docs/
                empty/
           14   hello.txt

    1 file(s), 2 dir(s)

    => ls host 0:0 docs
                ./
                ../
            5   note.txt

    1 file(s), 2 dir(s)

Configuration
-------------

The VFS form is available when CONFIG_CMD_VFS=y, which depends on
CONFIG_VFS=y. The legacy form is available when CONFIG_CMD_VFS=y or
CONFIG_CMD_FS_LEGACY=y.

Return value
------------

The return value $? is set to 0 (true) if the directory was listed,
1 (false) otherwise.

See also
--------

* :doc:`ext2ls<ext2ls>` for listing an ext filesystem without mounting it
* :doc:`ext4ls<ext4ls>` for that under its ext4 name
* :doc:`fatls<fatls>` for listing a FAT filesystem without mounting it
* :doc:`sqfsls<sqfsls>` for listing a SquashFS filesystem without mounting it
* :doc:`erofsls<erofsls>` for listing an EROFS filesystem without mounting it
* :doc:`cramfsls<cramfsls>` for listing a CRAMFS image held in memory,
  which has no block device to mount
* :doc:`zfsls<zfsls>` for listing a ZFS pool, which this command cannot
  read
* :doc:`fstypes<fstypes>` for the filesystem types this command can read
* :doc:`mount<mount>` for making a filesystem available to this command
* :doc:`size<size>` for asking about one file rather than listing them all
* :doc:`load<load>` for reading one of the files into memory
* :doc:`cat<cat>` for printing one of the files to the console
* :doc:`fs<fs>` for listing with the same command which mounts
* :doc:`host<host>` for the sandbox form which lists a directory on the host
