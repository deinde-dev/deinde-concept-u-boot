.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fstype (command)

fstype command
==============

Synopsis
--------

::

    fstype <interface> <dev[:part]> [<varname>]

Description
-----------

The fstype command reports which filesystem is on a partition. It probes the
partition with each of the filesystem drivers built into U-Boot, in turn, and
prints the name of the first which recognises it. With *varname* the name goes
into that environment variable instead of being printed, so a script can act
on it.

The names are the ones :doc:`fstypes<fstypes>` lists, such as ``fat``,
``ext4`` or ``sandbox``. Only a driver which is built in can be reported: for
a partition holding a filesystem U-Boot cannot read, the command prints
nothing and fails.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number. With no partition given, partition 1 is used, or the
    whole device if it has no partition table. A partition of 0 means the
    whole device and *auto* means the first bootable partition.

varname
    environment variable to set to the type, instead of printing it

Example
-------

This is sandbox, whose second mmc device holds a FAT partition and an ext4
one::

    => fstype mmc 1:1
    fat
    => fstype mmc 1:2
    ext4

With a variable name the type is stored rather than shown::

    => fstype mmc 1:1 myfs
    => echo $myfs
    fat

A filesystem which has no block device of its own takes whatever it uses in
place of a device number. Sandbox's own filesystem, which reaches the files of
the machine U-Boot is running on, takes ``-``::

    => fstype sandbox -
    sandbox

A device which is not there is reported before any filesystem is probed::

    => fstype mmc 9
    ** Bad device specification mmc 9 **
    Couldn't find partition mmc 9
    => echo $?
    1

The whole of that disk is a partition table rather than a filesystem, so
nothing recognises it and the command says so only through its return value::

    => fstype mmc 1:0
    => echo $?
    1

Configuration
-------------

The command is available if CONFIG_CMD_VFS=y, or if CONFIG_CMD_FS_LEGACY=y on
a build without the virtual filesystem layer. Both provide the same command.

Return value
------------

The return value $? is set to 0 (true) if the type was found, and to 1 (false)
if the device or partition could not be found, or if no built-in driver
recognises the filesystem. The last of those prints nothing, so the return
value is the only sign of it.

The variable is left alone when the command fails, so an old value survives a
failed lookup. Test $? rather than assuming the variable has been replaced.

See also
--------

* :doc:`fstypes<fstypes>` for the whole list of types this build can report
* :doc:`fsinfo<fsinfo>` for the block counts of the filesystem found here
* :doc:`fsuuid<fsuuid>` for the identifier recorded inside that filesystem
* :doc:`part<part>` for the partition table, which gives the type of the
  partition rather than of the filesystem in it
* :doc:`ls<ls>` for listing what the filesystem contains
* :doc:`load<load>` for reading a file out of it
