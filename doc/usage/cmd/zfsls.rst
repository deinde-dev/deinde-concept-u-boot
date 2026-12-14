.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zfsls (command)

zfsls command
=============

Synopsis
--------

::

    zfsls <interface> <dev[:part]> [directory]

Description
-----------

The zfsls command lists a ZFS pool held on a block device. U-Boot's ZFS
support is read-only and is separate from the generic filesystem layer, so
:doc:`ls<ls>` and :doc:`load<load>` cannot see a ZFS pool and there is no
command which writes to one.

The directory argument is more than a directory name: it is split at the
first '@' into the dataset to look in and the directory to list inside it:

* the part before the '@' names a dataset, relative to the pool's own root
  dataset, so ``/`` is the root dataset itself and ``/ROOT/default`` is the
  dataset of that name below it
* a name directly after the '@' selects a snapshot of that dataset rather
  than its live contents
* the rest is the directory to list, which defaults to the root of the
  dataset, so ``/@install`` lists the root of that snapshot

A path with no '@' in it names a dataset alone, and the command then lists
what lies below that dataset rather than any files: ``@``, standing for the
dataset's own contents, followed by each child dataset and each snapshot,
with a snapshot's name prefixed by '@'. Every one of those is shown as a
directory. The pool keeps datasets of its own, named ``$MOS``, ``$FREE``
and ``$ORIGIN``, which hold no files and are left out of the listing. The
default path is ``/``, which has no '@', so a bare
``zfsls <interface> <dev>`` gives this view of the pool and a path such as
``/@/`` is needed to list the files in the root dataset.

Each entry is shown on a line of its own, with ``<DIR>`` in front of a
directory and whitespace in front of anything else. Neither a size nor a
total is shown. Entries come out in the order the pool holds them.

The command reads all four vdev labels of the device or partition and uses
the newest uberblock any of them holds, so a pool whose first labels are
damaged is still read. It understands pool versions up to 28 and the
feature-flags version 5000, the fletcher2, fletcher4 and SHA256 checksums,
and the lzjb and gzip compression algorithms.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaults to 0 (whole device)

directory
    dataset and directory to list, defaults to /

Example
-------

These examples are derived from the code rather than captured from a
running board. They show a BeagleBone Black whose SD card holds a pool in
partition 1, where the root dataset has a boot directory holding a kernel
and a device tree::

    => zfsls mmc 0:1 /@/boot
                      zImage
                      am335x-boneblack.dtb

A directory is marked, so the same dataset listed from its root shows the
boot directory rather than its contents::

    => zfsls mmc 0:1 /@/
    <DIR>  boot

The listing can be taken from a snapshot called install instead::

    => zfsls mmc 0:1 /@install/boot
                      zImage
                      am335x-boneblack.dtb

With no path at all the pool is listed rather than any files, here with a
child dataset called ROOT beside the snapshot::

    => zfsls mmc 0:1
    <DIR>  @
    <DIR>  ROOT
    <DIR>  @install

A device which holds no pool is reported once the four labels have been
tried. This part is from sandbox, with a blkmap device of zeroed memory::

    => zfsls blkmap 0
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

A device which is not there is reported before the pool is touched::

    => zfsls mmc 7
    ** Bad device specification mmc 7 **

Configuration
-------------

The zfsls command is only available if CONFIG_CMD_ZFS=y, which also builds
the ZFS reader in fs/zfs. The option needs either CONFIG_DOS_PARTITION or
CONFIG_EFI_PARTITION, since a pool is normally held in a partition.

Return value
------------

The return value $? is set to 0 (true) if the listing was shown, 1 (false)
otherwise. A dataset or directory which is not there counts as a failure,
as does a device holding no pool.

A command line which cannot be acted on at all, such as one with no
interface or with more arguments than the command takes, shows the usage
message instead.

See also
--------

* :doc:`zfsload<zfsload>` for reading one of the listed files into memory
* :doc:`erofsls<erofsls>` for the same operation on an EROFS filesystem,
  which is read-only as well
* :doc:`ext4ls<ext4ls>` for the same operation on an ext4 filesystem
* :doc:`ls<ls>` for listing a directory on any filesystem the generic layer
  knows, which does not include ZFS
