.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ubifsload (command)

ubifsload command
=================

Synopsis
--------

::

    ubifsload <addr> <filename> [bytes]

Description
-----------

The ubifsload command reads a file from the UBIFS filesystem mounted by
ubifsmount into memory. A volume must be mounted first: the command has
no argument for a device, since UBIFS reads whichever volume is mounted.

addr
    address to load the file to, hexadecimal

filename
    path of the file within the volume. Leading slashes are ignored, so
    'boot/zImage' and '/boot/zImage' name the same file, and a symbolic
    link in the path is followed.

bytes
    maximum number of bytes to read, hexadecimal. The whole file is read
    where this is left out, where it is zero, or where it is larger than
    the file.

The number of bytes read is saved in the environment variable *filesize*,
which is left alone if the read fails.

The command reports a file it cannot find and a file it cannot read the
same way, as 'File not found'. A read which fails part-way is reported by
the UBIFS code as well, on the line before.

Example
-------

This is on an am335x board whose NAND holds a UBI volume called 'rootfs',
with UBI already attached to the 'NAND.file-system' partition::

    => ubifsmount ubi0:rootfs
    => ubifsload 82000000 /boot/zImage
    Loading file '/boot/zImage' to addr 0x82000000...
    Done
    => printenv filesize
    filesize=504700

A byte count stops the read short, so only the start of the file is
loaded::

    => ubifsload 82000000 /boot/zImage 1000
    Loading file '/boot/zImage' to addr 0x82000000...
    Done
    => printenv filesize
    filesize=1000

A file which is not in the filesystem is reported after the line saying
the load has started::

    => ubifsload 82000000 /nosuch
    Loading file '/nosuch' to addr 0x82000000...
    ** File not found /nosuch **
    => echo $?
    1

The check for a mounted volume comes before the arguments are looked at,
so it is this message which appears even where the command line is
incomplete::

    => ubifsumount
    Unmounting UBIFS volume rootfs!
    => ubifsload 82000000
    UBIFS not mounted, use ubifsmount to mount volume first!
    => echo $?
    1

Configuration
-------------

The command is only available if CONFIG_CMD_UBIFS=y, which is the default
where CONFIG_CMD_UBI=y.

Return value
------------

The return value $? is 0 (true) if the file is read. It is 1 (false) if
no volume is mounted, or the file is not in the filesystem, or the read
fails. A command line with no filename, or with an address which is not a
number, shows the usage message instead, as does one with an option, since
the command has none.

See also
--------

* :doc:`ubifsmount<ubifsmount>` for mounting the volume to read
* :doc:`ubifsls<ubifsls>` for finding out what the volume holds
* :doc:`ubifsumount<ubifsumount>` for unmounting it again
* :doc:`load<load>` for reading the same filesystem through the 'ubi'
  interface, or a file from any other filesystem
* :doc:`size<size>` for the size of a file without reading it
