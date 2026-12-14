.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: umount (command)

umount command
==============

Synopsis
--------

::

    umount <mountpoint>
    umount <device>
    umount -a

Description
-----------

The umount command detaches a mounted filesystem from the VFS namespace.

The path must name a mount point exactly, as the :doc:`mount<mount>`
command lists it: a path inside the filesystem, or the root ``/``, is
not one and is refused. The mount point itself stays in the listing of
the directory above it, although there is nothing behind it to list.

Given the path of a block device or partition in ``/dev``, such as
``/dev/mmc1.2``, unmounts the filesystem on it, wherever it is mounted.

With ``-a``, unmounts all currently mounted filesystems, apart from the
one on ``/dev``, which holds the block devices, as on Linux. That
succeeds whether or not anything is mounted.

The ``umount`` command is also available as ``fs umount``; see :doc:`fs`.

mountpoint
    path of an existing mount point to unmount

device
    path of a block device or partition in ``/dev`` which is mounted

Example
-------

The command says nothing when it works::

    => mount hostfs /host
    => umount /host

A path which is not a mount point is reported along with the error
number, and so is a mount point which has gone already::

    => umount /host/doc
    umount failed: -2: No such file or directory
    => umount /host
    umount failed: -2: No such file or directory

Unmount everything::

    => mount hostfs /host
    => mount hostfs /other
    => mount
    /dev                 devfs
    /host                hostfs
    /other               hostfs
    => umount -a
    => mount
    /dev                 devfs

Configuration
-------------

The umount command is available when CONFIG_CMD_VFS=y.

Return value
------------

The return value $? is set to 0 (true) if the unmount succeeded,
1 (false) otherwise.

See also
--------

* :doc:`mount<mount>` for attaching a filesystem, and for the list of
  mount points which this command takes
* :doc:`df<df>` for the space used in each mount before it goes
* :doc:`ls<ls>` for listing the root, which still shows the mount point
  once the filesystem is detached
* :doc:`fs<fs>` for unmounting with the same command which mounts
