.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: df (command)

df command
==========

Synopsis
--------

::

    df [<path>]

Description
-----------

The df command displays filesystem usage statistics. With no arguments
it shows the root and then all mounts. With a path, it shows the
filesystem containing that path.

The columns are the mount point, the block size of the filesystem and
the total, used and free space in bytes. The *Size* column repeats the
total in units of KiB, MiB or GiB and appears only when a path is given,
since it describes a single filesystem.

Not all filesystems report their usage. ext4, FAT and ramfs provide full
statistics, and sandbox hostfs reports the host filesystem which holds its
files. One which does not, such as ISO 9660, shows dashes in the listing
of all mounts, and naming it reports that the filesystem has no such
function. The root, like any ramfs, reports the space its files use, with
the space free in the heap as the space it has left.

path
    absolute or relative path within a mounted filesystem (optional)

Example
-------

Here sandbox has an ext4 image mounted at ``/mnt`` and its own host
filesystem at ``/host``::

    => df
    Filesystem        Blksz      Total       Used       Free  Size
    /                  1024  133107712          0  133107712
    /dev                  -          -          -          -
    /mnt               4096    2097152     114688    1982464
    /host              4096 3697941176320 3366930374656 331010801664
    => df /mnt
    Filesystem        Blksz      Total       Used       Free  Size
    /mnt               4096    2097152     114688    1982464  2.0 MiB

A filesystem which does not report its usage, here an ISO 9660 image
mounted at ``/cd``, and a path with no filesystem mounted behind it, are
reported along with the error number::

    => df /cd
    Error: -38: Function not implemented
    => df /nowhere
    Error: -2: No such file or directory

Configuration
-------------

The df command is available when CONFIG_CMD_VFS_EXTRA=y.

Return value
------------

The return value $? is set to 0 (true) if the statistics were
retrieved, 1 (false) otherwise.

See also
--------

* :doc:`mount<mount>` for attaching a filesystem, which this command
  then reports on
* :doc:`umount<umount>` for detaching one
* :doc:`size<size>` for the size of a single file
* :doc:`ls<ls>` for the sizes of the files in a directory
* :doc:`fsinfo<fsinfo>` for the same counts of a filesystem reached by the
  legacy commands, which is the form a build with CONFIG_VFS=n has
