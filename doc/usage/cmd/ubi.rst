.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ubi (command)

ubi command
===========

Synopsis
--------

::

    ubi part [part] [offset]
    ubi detach
    ubi info [layout]
    ubi list [-numeric] [varname]
    ubi check volume
    ubi create[vol] volume [size] [type] [id] [--skipcheck]
    ubi remove[vol] volume
    ubi rename oldname newname
    ubi skipcheck volume on|off
    ubi write[vol] address volume size
    ubi write.part address volume size [fullsize]
    ubi read[vol] address volume [size]

Description
-----------

The ubi command provides access to UBI (Unsorted Block Images), a layer
above MTD which presents a flash device as a set of named volumes. UBI
handles wear levelling and bad eraseblocks itself, so a volume is a
contiguous space which can be written any number of times without the
caller tracking the state of the flash.

UBI must be attached to an MTD partition with *ubi part* before any other
sub-command works. Attaching scans the whole device, which can take a
while on a large chip, and leaves the device attached until *ubi detach*
or another *ubi part*.

All numbers are in hexadecimal, including volume sizes and IDs.

part
    Attach UBI to the MTD partition *part*, detaching whatever is attached
    already. The optional *offset* gives the VID header offset in bytes,
    for a device whose layout does not match the default. With no
    arguments the current device and partition are shown.

detach
    Detach UBI from its MTD partition. Any mounted UBIFS filesystem is
    unmounted first.

info
    Show information about the attached device: its size, the physical and
    logical eraseblock sizes, the number of good and bad eraseblocks and
    the erase counters. With *layout* (or any word starting with 'l') the
    volume table is shown instead, one record for each volume, including
    the internal layout volume.

list
    Print the volume ID and name of each user volume, one per line. With a
    *varname* the list is placed in that environment variable instead,
    separated by spaces: the names, or the IDs where *-numeric* is given.
    A device with no user volume leaves the variable unset, since an empty
    value deletes it.

check
    Check whether a volume of that name exists, reporting the answer
    through the return value only.

create
    Create volume *volume*. The *size* is the number of bytes to reserve,
    defaulting to the whole free space, which '-' also selects. The *type*
    is 's[tatic]' or 'd[ynamic]', the default being dynamic: a static
    volume records how much of it holds data and is protected by a CRC,
    while a dynamic volume is a plain read/write space. The *id* chooses
    the volume ID rather than letting UBI pick one. With *--skipcheck*
    the CRC of a static volume is not checked when it is attached, which
    is worth having for a large volume read at every boot.

remove
    Remove volume *volume*, freeing the eraseblocks it reserves.

rename
    Rename volume *oldname* to *newname*, which must not exist already.

skipcheck
    Set or clear the skip-check flag of a volume, as *--skipcheck* does at
    creation time.

write
    Write *size* bytes from memory at *address* into volume *volume*. The
    whole volume is updated, so *size* is also the amount of data the
    volume is recorded as holding.

write.part
    Write part of a volume. The first call gives *fullsize*, the total
    size of the update, and starts it; each later call leaves *fullsize*
    out and adds another *size* bytes. The volume is marked as holding
    data once the full size has been written.

read
    Read *size* bytes from volume *volume* into memory at *address*,
    setting 'filesize' to the number of bytes read. Without a *size* the
    whole of the volume's data is read, which for a dynamic volume is
    everything it reserves rather than the amount last written.

Example
-------

This attaches UBI to an MTD partition of the sandbox NAND device, creates
a volume and writes to it::

    => ubi part nand2
    ubi0: attaching mtd2
    ubi0: scanning is finished
    ubi0: empty MTD device detected
    ubi0: attached mtd2 (name "nand2", size 4 MiB)
    ubi0: PEB size: 8192 bytes (8 KiB), LEB size: 7168 bytes
    ubi0: min./max. I/O unit sizes: 512/512, sub-page size 512
    ubi0: VID header offset: 512 (aligned 512), data offset: 1024
    ubi0: good PEBs: 512, bad PEBs: 0, corrupted PEBs: 0
    ubi0: user volume: 0, internal volumes: 1, max. volumes count: 41
    ubi0: max/mean erase counter: 0/0, WL threshold: 4096, image sequence number: 0
    ubi0: available PEBs: 498, total reserved PEBs: 14, PEBs reserved for bad PEB handling: 10
    => ubi part
    Device 0: ubi0, MTD partition nand2
    => ubi create data 4000
    Created dynamic volume data of size 16384
    => ubi list
    0: data
    => mw.b 1000 5a 1000
    => ubi write 1000 data 1000
    4096 bytes written to volume data
    => ubi read 2000 data
    No size specified -> Using max size (21504)
    21504 bytes read from volume data to 0x2000
    => echo $filesize
    5400
    => ubi remove data
    Removed UBI volume data (id 0)
    => ubi detach
    ubi0: detaching mtd2
    ubi0: mtd2 is detached

This shows the device information::

    => ubi info
    UBI: MTD device name:            "nand2"
    UBI: MTD device size:            4 MiB
    UBI: physical eraseblock size:   8192 bytes (8 KiB)
    UBI: logical eraseblock size:    7168 bytes
    UBI: number of good PEBs:        512
    UBI: number of bad PEBs:         0
    UBI: smallest flash I/O unit:    512
    UBI: VID header offset:          512 (aligned 512)
    UBI: data offset:                1024
    UBI: max. allowed volumes:       41
    UBI: wear-leveling threshold:    4096
    UBI: number of internal volumes: 1
    UBI: number of user volumes:     1
    UBI: available PEBs:             495
    UBI: total number of reserved PEBs: 17
    UBI: number of PEBs reserved for bad PEB handling: 10
    UBI: max/mean erase counter: 2/0

Configuration
-------------

The command is only available if CONFIG_CMD_UBI=y. The rename
sub-command needs CONFIG_CMD_UBI_RENAME=y as well, and *ubi detach*
unmounts a UBIFS filesystem only where CONFIG_CMD_UBIFS=y.

Return value
------------

The return value $? is 0 (true) if the command succeeds. For *check* it
is 0 if the volume exists and 1 if it does not. Otherwise it is 1 (false)
if no device is attached, the partition or volume cannot be found, or the
operation fails.

See also
--------

* :doc:`mtd<mtd>` for the layer UBI sits on, which reads and writes the
  flash directly
* :doc:`mtdparts<mtdparts>` for defining the partition which *ubi part*
  attaches to
* :doc:`nand<nand>` for raw NAND operations on the same chip
* :doc:`onenand<onenand>` for the same operations where the chip is a
  OneNAND one
* :doc:`ubifsmount<ubifsmount>` and :doc:`ubifsload<ubifsload>` for reading
  a UBIFS filesystem held in a UBI volume
