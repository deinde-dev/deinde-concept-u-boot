.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mbr (command)

mbr command
===========

Synopsis
--------

::

    mbr verify <interface> <dev> [<partition list>]
    mbr write <interface> <dev> [<partition list>]

Description
-----------

The mbr command lets users create or verify the MBR (Master Boot Record)
partition layout based on the provided text description. The partition
layout is alternatively read from the 'mbr_parts' environment variable.
This can be used in scripts to help system image flashing tools to ensure
proper partition layout.

interface
    interface for accessing the block device (mmc, scsi, usb, ...)

dev
    device number

partition list
    Describes the partition layout, in the syntax below. If it is omitted,
    the 'mbr_parts' environment variable is used instead.

The syntax of the text description of the partition list is similar to
the one used by the :doc:`gpt command <gpt>`. The list holds one or more
partition descriptors separated by a ';', each of them holding fields
separated by a ','. A field is either 'key=value' or a flag on its own.

Supported partition parameters are:

* name (currently ignored)
* start (partition start offset in bytes)
* size (in bytes or '-' to expand it to the whole free area)
* bootable (boolean flag)
* id (MBR partition type)

The 'size' and 'id' fields are required; the rest are optional. The first
descriptor can also carry 'uuid_disk=<ID>', which sets the 32-bit disk
signature.

If one wants to create more than 4 partitions, an 'Extended' primary
partition (with 0x05 ID) has to be explicitly provided as a one of the
first 4 entries.

Example
-------

Create two partitions on the first MMC device and check the result::

    => env set mbr_parts 'name=boot,start=0x10000,size=0x20000,bootable,id=0x0e;name=rootfs,size=0x40000,id=0x83'
    => mbr write mmc 0
    MBR: write success!
    => mbr verify mmc 0
    MBR: verify success!
    => part list mmc 0

    Partition Map for mmc device 0  --   Partition Type: DOS

    Part	Start Sector	Num Sectors	UUID		Type
      1	128       	256       	00000000-01	0e Boot
      2	384       	512       	00000000-02	83

Here is an example of how to create six partitions (three on the 'extended
volume'), some of them of predefined sizes::

    => env set mbr_parts 'name=boot,start=4M,size=128M,bootable,id=0x0e;\
    name=rootfs,size=3072M,id=0x83;\
    name=system-data,size=512M,id=0x83;\
    name=[ext],size=-,id=0x05;\
    name=user,size=-,id=0x83;\
    name=modules,size=100M,id=0x83;\
    name=ramdisk,size=8M,id=0x83'
    => mbr write mmc 0

The verify sub-command is especially useful in system update scripts::

    => if mbr verify mmc 0; then
         echo MBR layout is up to date
       else
         echo MBR layout needs to be updated
       fi

Return value
------------

The return value $? is 0 (true) if the table is written, or if it matches
the one on the device, and 1 (false) if it is not. It is 1 as well when the
device is not present and when the arguments are wrong, in which case the
command shows its usage message.

Configuration
-------------

To use the mbr command you must specify CONFIG_CMD_MBR=y.

See also
--------

* :doc:`gpt<gpt>` for the GUID Partition Table, whose partition list uses
  the same syntax
* :doc:`part<part>` for listing the partitions the command has written
* :doc:`read<read>` and :doc:`write<write>` for reading and writing the
  blocks a partition holds
