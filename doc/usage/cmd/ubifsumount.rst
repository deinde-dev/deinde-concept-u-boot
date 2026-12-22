.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ubifsumount (command)

ubifsumount command
===================

Synopsis
--------

::

    ubifsumount

Description
-----------

The ubifsumount command unmounts the UBIFS filesystem mounted by
ubifsmount, freeing the memory UBIFS holds and leaving the UBI volume
untouched. The command takes no arguments, since only one filesystem is
mounted at a time.

Unmounting is not needed before mounting another volume, which unmounts
the first itself, nor before detaching UBI: *ubi detach* unmounts the
filesystem as part of its work.

A mount which fails still leaves UBIFS initialised, so an ubifsumount
after one succeeds, with nothing to report.

Example
-------

This is on an am335x board whose NAND holds a UBI volume called 'rootfs'.
The volume name in the message is the UBI volume, without the device
part::

    => ubifsmount ubi0:rootfs
    => ubifsumount
    Unmounting UBIFS volume rootfs!
    => echo $?
    0

With nothing mounted the command reports a failure::

    => ubifsumount
    No UBIFS volume mounted!
    => echo $?
    1

After a mount which failed there is nothing to unmount, but the command
still succeeds::

    => ubifsmount ubi0:nosuch
    UBIFS error (pid: 1): cannot open "ubi0:nosuch", error -19
    Error reading superblock on volume 'ubi0:nosuch' errno=-19!
    => ubifsumount
    => echo $?
    0

Configuration
-------------

The command is only available if CONFIG_CMD_UBIFS=y, which is the default
where CONFIG_CMD_UBI=y.

Return value
------------

The return value $? is 0 (true) if UBIFS has been mounted since the last
unmount, whether or not the mount succeeded. It is 1 (false) if UBIFS has
not been used at all. A command line with any argument, or with an option,
shows the usage message instead.

See also
--------

* :doc:`ubifsmount<ubifsmount>` for mounting a volume in the first place
* :doc:`ubifsls<ubifsls>` for listing a directory of the mounted volume
* :doc:`ubifsload<ubifsload>` for reading a file from it
* :doc:`ubi<ubi>` for detaching UBI, which unmounts the filesystem as well
