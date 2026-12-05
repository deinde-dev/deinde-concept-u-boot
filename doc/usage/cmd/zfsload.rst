.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zfsload (command)

zfsload command
===============

Synopsis
--------

::

    zfsload <interface> <dev[:part]> [addr] [filename] [bytes]

Description
-----------

The zfsload command reads a file from a ZFS pool held on a block device
into memory. U-Boot's ZFS support is read-only and is separate from the
generic filesystem layer, so :doc:`load<load>` cannot read a ZFS pool.

The file name is a path within the pool, split at the first '@' into the
dataset to read from and the file to read inside it, exactly as
:doc:`zfsls<zfsls>` describes. A path with no '@' in it names a dataset
alone and so cannot name a file, which means a plain file in the root
dataset is reached as ``/@/<file>``.

Once the file has been read, the address becomes the default for the image
commands and $filesize is set to the number of bytes read, in hex.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaults to 0 (whole device)

addr
    address to load the file to, defaulting to $loadaddr, or to
    CONFIG_SYS_LOAD_ADDR where that variable is not set

filename
    dataset and file to read, defaulting to $bootfile

bytes
    number of bytes to read, defaulting to 0, which reads the whole file.
    A value larger than the file reads the whole file as well

Example
-------

This example is derived from the code rather than captured, since sandbox
has no way to make a ZFS pool. It shows a BeagleBone Black whose SD card
holds a pool in partition 1, where the root dataset has a boot directory
holding a 4MB kernel::

    => zfsload mmc 0:1 0x82000000 /@/boot/zImage
    Loading file "/@/boot/zImage" from mmc device 0:1
    4194304 bytes read
    => echo $filesize
    400000

Asking for fewer bytes than the file holds reads just those::

    => zfsload mmc 0:1 0x82000000 /@/boot/zImage 1000
    Loading file "/@/boot/zImage" from mmc device 0:1
    4096 bytes read

The remaining examples are from sandbox. With no file name and no $bootfile
there is nothing to read::

    => zfsload host 0
    ** No boot file defined **

A device which holds no pool is reported once the four vdev labels have
been tried, here with a blkmap device of zeroed memory carrying a
partition table::

    => zfsload blkmap 0:1 2000000 /@/boot/zImage
    Loading file "/@/boot/zImage" from blkmap device 0:1
    zfs incorrect nvlist header
    zfs pool state not found
    zfs error checking label 0
    zfs incorrect nvlist header
    zfs pool state not found
    zfs error checking label 1
    zfs incorrect nvlist header
    zfs pool state not found
    zfs error checking label 2
    zfs incorrect nvlist header
    zfs pool state not found
    zfs error checking label 3
    couldn't find a valid ZFS label
    ** File not found /@/boot/zImage **

A device which is not there is reported before the pool is touched, though
only once the command has a file name to work with::

    => zfsload mmc 7 2000000 /@/boot/zImage
    ** Bad device specification mmc 7 **

Configuration
-------------

The zfsload command is only available if CONFIG_CMD_ZFS=y, which also
builds the ZFS reader in fs/zfs. The option needs either
CONFIG_DOS_PARTITION or CONFIG_EFI_PARTITION, since a pool is normally held
in a partition.

Return value
------------

The return value $? is set to 0 (true) if the file was read, 1 (false)
otherwise. A file which is not there counts as a failure, as does a device
holding no pool and a file the reader cannot decompress.

A command line which cannot be acted on at all, such as one with no device
or with more arguments than the command takes, shows the usage message
instead.

See also
--------

* :doc:`zfsls<zfsls>` for finding the name of a file to read
* :doc:`erofsload<erofsload>` for the same operation on an EROFS
  filesystem, which is read-only as well
* :doc:`ext4load<ext4load>` for the same operation on an ext4 filesystem
* :doc:`load<load>` for reading a file from any filesystem the generic
  layer knows, which does not include ZFS
