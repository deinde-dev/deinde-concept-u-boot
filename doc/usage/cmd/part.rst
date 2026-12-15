.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: part (command)

part command
============

Synopsis
--------

::

    part uuid <interface> <dev>:<part> [varname]
    part list <interface> <dev> [flags] [varname]
    part start <interface> <dev> <part> [varname]
    part size <interface> <dev> <part> [varname]
    part number <interface> <dev> <part> [varname]
    part name <interface> <dev> <part> [varname]
    part set <interface> <dev> <type>
    part type <interface> <dev>:<part> [varname]
    part types
    part dupcheck

Description
-----------

The `part` command is used to manage disk partition related commands.

The 'part uuid' command prints or sets an environment variable to partition UUID

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition number
    varname
        an optional environment variable to store the current partition UUID value into.

The 'part list' command prints or sets an environment variable to the list of partitions

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    flags
        -bootable
            lists only bootable partitions
    varname
        an optional environment variable to store the list of partitions value
        into. An empty list, which is what -bootable produces where no
        partition is bootable, deletes the variable instead of setting it.

The 'part start' command prints or sets an environment variable to the start of
the partition (in blocks), part can be either partition number, partition UUID
or partition name.

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition number, partition UUID or partition name
    varname
        an optional environment variable to store the current start of the
        partition value into.

The 'part size' command prints or sets an environment variable to the size of
the partition (in blocks), part can be either partition number, partition UUID
or partition name.

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition number, partition UUID or partition name
    varname
        an optional environment variable to store the current size of the
        partition value into.

The 'part number' command prints or sets an environment variable to the
partition number using the partition name, part must be specified as partition
UUID or partition name.

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition UUID or partition name
    varname
        an optional environment variable to store the current partition number
        value into

The 'part name' command prints or sets an environment variable to the partition
name using the partition number, part must be specified as partition number.

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition number
    varname
        an optional environment variable to store the current partition name
        into

The 'part set' command sets the partition-table type of a device, which decides
how the whole table is read. This is useful when autodetection fails or does not
do the correct thing. The table is printed once the new type is in place:

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    type
        partition-table type to use (see 'part types' to check available types)

The 'part type' command, which comes with CONFIG_PARTITION_TYPE_GUID, prints or
sets an environment variable to the partition type UUID.

    interface
        interface for accessing the block device (mmc, sata, scsi, usb, ....)
    dev
        device number
    part
        partition number
    varname
        a variable to store the current partition type UUID value into

The 'part types' command list supported partition table types.

The 'part dupcheck' command, which comes with CONFIG_CMD_PART_DUPCHECK, probes
every block device and reports any partition UUID (PARTUUID) or partition label
(PARTLABEL) which appears more than once, naming each device and partition that
carries it. A boot script can use it to notice a cloned disk, since the command
fails when it finds a duplicate.

Examples
--------

This shows each sub-command on sandbox, using a two-partition device built out
of memory with :doc:`blkmap<blkmap>`::

    => mw.b 0x1000000 0 0x100000
    => blkmap create 0
    Created "0"
    => blkmap map 0 0 0x800 mem 0x1000000
    Block 0x0+0x800 mapped to 0x1000000
    => gpt write blkmap 0 'name=first,start=0x40000,size=0x40000,uuid=24156b69-3378-497f-bb3e-b982223de528;name=second,start=0x80000,size=0x40000,uuid=5272ee44-29ab-4d46-af6c-4b45ac67d3b7'
    Writing GPT: success!
    => part list blkmap 0

    Partition Map for blkmap device 0  --   Partition Type: EFI

    Part	Start LBA	End LBA		Name
    	Attributes
    	Type GUID
    	Partition GUID
      1	0x00000200	0x000003ff	"first"
    	attrs:	0x0000000000000000
    	type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
    		(data)
    	guid:	24156b69-3378-497f-bb3e-b982223de528
      2	0x00000400	0x000005ff	"second"
    	attrs:	0x0000000000000000
    	type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
    		(data)
    	guid:	5272ee44-29ab-4d46-af6c-4b45ac67d3b7
    => part list blkmap 0 nums
    => print nums
    nums=1 2
    => part uuid blkmap 0:1
    24156b69-3378-497f-bb3e-b982223de528
    => part uuid blkmap 0:2 myuuid
    => print myuuid
    myuuid=5272ee44-29ab-4d46-af6c-4b45ac67d3b7
    => part start blkmap 0 2 start
    => print start
    start=400
    => part size blkmap 0 2 size
    => print size
    size=200
    => part number blkmap 0 second num
    => print num
    num=0x2
    => part name blkmap 0 1 name
    => print name
    name=first
    => part type blkmap 0:1
    ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
    => part types
    Supported partition tables: EFI, DOS, ISO, MTD, ubi

Carrying on from there, a second device holding one of the same partition UUIDs
is what 'part dupcheck' looks for. The count of partitions it gives covers every
block device it probed, not just these two::

    => mw.b 0x2000000 0 0x100000
    => blkmap create 1
    Created "1"
    => blkmap map 1 0 0x800 mem 0x2000000
    Block 0x0+0x800 mapped to 0x2000000
    => gpt write blkmap 1 'name=copy,start=0x40000,size=0x40000,uuid=24156b69-3378-497f-bb3e-b982223de528'
    Writing GPT: success!
    => part dupcheck
    Warning: duplicate PARTUUID 24156b69-3378-497f-bb3e-b982223de528 (2 copies)
      found on blkmap-0.blk:1
      found on blkmap-1.blk:1
    Found 1 duplicate PARTUUID(s) (2 total copies) among 5 partitions
    No duplicate PARTLABELs found (5 labels)

Reading the first device as DOS instead shows only the protective master boot
record which 'gpt write' leaves at the front of it::

    => part set blkmap 0 dos

    Partition Map for blkmap device 0  --   Partition Type: DOS

    Part	Start Sector	Num Sectors	UUID		Type
      1	1         	2047      	00000000-01	ee
    => part set blkmap 0 nosuch
    Unknown partition type 'nosuch'

This shows looking at a device with multiple partition tables::

    => virtio scan
    => part list virtio 0

    Partition Map for VirtIO device 0  --   Partition Type: EFI

    Part	Start LBA	End LBA		Name
            Attributes
            Type GUID
            Partition GUID
    1	0x00000040	0x0092b093	"ISO9660"
            attrs:	0x1000000000000001
            type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
            guid:	a0891d7e-b930-4513-94d8-f629dbd637b2
    2	0x0092b094	0x0092d7e7	"Appended2"
            attrs:	0x0000000000000000
            type:	c12a7328-f81f-11d2-ba4b-00a0c93ec93b
            guid:	a0891d7e-b930-4513-94db-f629dbd637b2
    3	0x0092d7e8	0x0092da3f	"Gap1"
            attrs:	0x1000000000000001
            type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
            guid:	a0891d7e-b930-4513-94da-f629dbd637b2
    => ls virtio 0:3
    => part types
    Supported partition tables: EFI, DOS, ISO
    => part set virtio 0 dos

    Partition Map for VirtIO device 0  --   Partition Type: DOS

    Part	Start Sector	Num Sectors	UUID		Type
    1	1         	9624191   	00000000-01	ee
    => part set virtio 0 iso

    Partition Map for VirtIO device 0  --   Partition Type: ISO

    Part   Start     Sect x Size Type
    1     3020        4    512 U-Boot
    2  9613460    10068    512 U-Boot
    => part set virtio 0 efi

    Partition Map for VirtIO device 0  --   Partition Type: EFI

    Part	Start LBA	End LBA		Name
            Attributes
            Type GUID
            Partition GUID
    1	0x00000040	0x0092b093	"ISO9660"
            attrs:	0x1000000000000001
            type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
            guid:	a0891d7e-b930-4513-94d8-f629dbd637b2
    2	0x0092b094	0x0092d7e7	"Appended2"
            attrs:	0x0000000000000000
            type:	c12a7328-f81f-11d2-ba4b-00a0c93ec93b
            guid:	a0891d7e-b930-4513-94db-f629dbd637b2
    3	0x0092d7e8	0x0092da3f	"Gap1"
            attrs:	0x1000000000000001
            type:	ebd0a0a2-b9e5-4433-87c0-68b6b72699c7
            guid:	a0891d7e-b930-4513-94da-f629dbd637b2
    =>

Return value
------------

The return value $? is 0 (true) if the sub-command succeeds and 1 (false) if it
fails, which happens when the device or the partition cannot be found, when
'part set' is given a partition-table type no driver provides, and when
'part dupcheck' finds a duplicate. A sub-command which is not recognised, or
which is given the wrong number of arguments, shows the usage message and
returns 1 as well.

See also
--------

* :doc:`part_find<part_find>` for finding a partition by its type GUID, rather
  than looking one up on a device named here
* :doc:`clone<clone>` for copying a whole device, partition table and all,
  without regard to the partitions listed here
* :doc:`ide<ide>` for the partition table of an IDE drive alone, along with
  the other operations that interface provides
* :doc:`nvme<nvme>` for the same on an NVMe namespace
* :doc:`gpt<gpt>` for writing a GUID Partition Table to a device
* :doc:`lsblk<lsblk>` for the devices which can be given to this command
* :doc:`mbr<mbr>` for writing an MBR partition table to a device
* :doc:`uuid<uuid>` for generating an identifier of the kind listed here
