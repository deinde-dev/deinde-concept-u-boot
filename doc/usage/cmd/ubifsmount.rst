.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ubifsmount (command)

ubifsmount command
==================

Synopsis
--------

::

    ubifsmount <volume-name>

Description
-----------

The ubifsmount command mounts a UBIFS filesystem held in a UBI volume, so
that the files in it can be read. UBIFS is a filesystem for raw flash: it
sits on a UBI volume, which in turn sits on an MTD partition.

UBI must be attached to that partition first, with *ubi part*. U-Boot
mounts the filesystem read-only, so nothing can be written to it, and only
one filesystem is mounted at a time: mounting a second volume unmounts the
first.

volume-name
    the volume holding the filesystem. The name must begin with 'ubi' and
    takes one of four forms:

    ubi:name
        the volume called *name* on UBI device 0
    ubiX:name
        the volume called *name* on UBI device *X*
    ubiY
        volume number *Y* on UBI device 0
    ubiX_Y
        volume number *Y* on UBI device *X*

    An exclamation mark can be used in place of the colon, for a shell
    which treats a colon specially.

The mounted filesystem is read with the ubifsls and ubifsload commands, or
through the 'ubi' interface of the generic filesystem commands such as ls
and load.

UBIFS reports the size and layout of the filesystem as it mounts, but
those messages need CONFIG_LOGLEVEL=6 or more and are dropped by
CONFIG_UBIFS_SILENCE_MSG, so a successful mount usually prints nothing.

Example
-------

This is on an am335x board whose NAND holds a UBI volume called 'rootfs',
with UBI already attached to the 'NAND.file-system' partition::

    => ubifsmount ubi0:rootfs
    => echo $?
    0

A volume which the device does not have is reported twice, once by the
UBIFS code and once by the command::

    => ubifsmount ubi0:nosuch
    UBIFS error (pid: 1): cannot open "ubi0:nosuch", error -19
    Error reading superblock on volume 'ubi0:nosuch' errno=-19!

A name which does not begin with 'ubi' is refused before any device is
looked at, so the error is -EINVAL rather than -ENODEV::

    => ubifsmount rootfs
    UBIFS error (pid: 1): cannot open "rootfs", error -22
    Error reading superblock on volume 'rootfs' errno=-22!

Configuration
-------------

The command is only available if CONFIG_CMD_UBIFS=y, which is the default
where CONFIG_CMD_UBI=y.

Return value
------------

The return value $? is 0 (true) if the filesystem is mounted. It is
1 (false) if the volume cannot be opened or holds no UBIFS filesystem. A
command line with no volume name, or with more than one, shows the usage
message instead, as does one with an option, since the command has none.

See also
--------

* :doc:`ubifsls<ubifsls>` for listing a directory of the mounted volume
* :doc:`ubifsload<ubifsload>` for reading a file from it
* :doc:`ubifsumount<ubifsumount>` for unmounting the filesystem again
* :doc:`ubi<ubi>` for attaching UBI to the MTD partition the volume lives on
* :doc:`mtdparts<mtdparts>` for defining that partition
* :doc:`nand<nand>` for raw access to the same flash chip
* :doc:`ls<ls>` and :doc:`load<load>` for reading a mounted volume through
  the 'ubi' interface
