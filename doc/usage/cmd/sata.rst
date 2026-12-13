.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: sata (command)

sata command
============

Synopsis
--------

::

    sata init [<dev>]
    sata stop [<dev>]
    sata info
    sata device [<dev>]
    sata part [<dev>]
    sata read <addr> <blk#> <cnt>
    sata write <addr> <blk#> <cnt>

Description
-----------

The sata command provides access to the drives attached to the AHCI
controllers which U-Boot knows about. It starts and stops a controller, lists
the drives it has found, selects the one which later commands work on, shows
its partitions and copies raw blocks between the drive and memory.

Apart from the init and stop sub-commands it is the same command as ide, nvme,
scsi, usb and virtio provide, so the rest of the sub-commands and their output
are shared with those.

dev
    device number, counted from 0 in the order the drives are found

addr
    memory address to read into or write from

blk#
    first block to transfer, numbered from 0

cnt
    number of blocks to transfer

Any sub-command other than init and stop starts the first controller if that
has not happened yet, so init is needed only to pick a controller other than
the first, or to look again once a drive has been attached.

sata init
~~~~~~~~~

This probes the given controller, or the first one if no device number is
given, and binds a block device for each drive attached to it. A device number
which names no controller falls back to the first one. Where another
sub-command has already started a controller, it is stopped first, so the
drives are found again from scratch.

sata stop
~~~~~~~~~

This unbinds the block devices of every AHCI controller and then removes the
given controller, or the first one if no device number is given. Unlike init
it does not fall back, so a device number which names no controller is an
error. Nothing is current afterwards, so the next sub-command starts a
controller again.

sata info
~~~~~~~~~

This lists the drives, giving the model, firmware revision and serial number
the drive reports, its type and its capacity. Nothing is printed when no drive
is present.

sata device
~~~~~~~~~~~

With no argument this shows the current device; with one it makes that device
current. The read, write and part sub-commands all work on the current device.

sata part
~~~~~~~~~

This prints the partition table of the given device, or of every device when
none is given.

sata read
~~~~~~~~~

This reads cnt blocks starting at block blk# into memory at addr.

sata write
~~~~~~~~~~

This writes cnt blocks from memory at addr to the drive, starting at block
blk#.

Example
-------

Sandbox has an emulated AHCI controller with a single drive behind it, held in
memory, so the output below is from a sandbox run.

Starting the controller says nothing; the listing afterwards shows the drive it
found::

    => sata init
    => sata info
    Device 0: Model: SANDBOX SATA Firm: 1.0 Ser#: 0123456789
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)

Asking for the current device names the interface as well; selecting one says
that it is now current::

    => sata device

    sata device 0: Model: SANDBOX SATA Firm: 1.0 Ser#: 0123456789
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)
    => sata device 0

    Device 0: Model: SANDBOX SATA Firm: 1.0 Ser#: 0123456789
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)
    ... is now current device

The emulated drive has no partition table, so the listing reports that and
still succeeds::

    => sata part

    no sata partition table available
    => echo $?
    0

Each transfer says what it is about to do, then how it went. Here two blocks
are written and read back::

    => sata write 100000 100 2

    sata write: device 0 block # 256, count 2 ... 2 blocks written: OK
    => sata read 200000 100 2

    sata read: device 0 block # 256, count 2 ... 2 blocks read: OK

A transfer which runs off the end of the drive fails. The driver refuses it
outright, so the error code appears where the number of blocks belongs::

    => sata read 100000 fff 2

    sata read: device 0 block # 4095, count 2 ... -22 blocks read: ERROR
    => echo $?
    1

Asking for a controller which is not there says so::

    => sata stop 99
    Cannot find SATA device 99 (err=-19)
    => echo $?
    1

Return value
------------

The return value $? is 0 (true) if the sub-command succeeds and 1 (false) if
it fails, if the sub-command is not recognised or if its arguments are wrong.

A transfer succeeds only when every block asked for is transferred, the number
done being shown before the verdict. Where the driver fails the transfer
outright that number is the negative error code rather than a block count.

Note that 'sata info' returns 0 even when no drive is present, and so does
'sata part', which reports a missing partition table rather than failing.

Configuration
-------------

The command is only available if CONFIG_CMD_SATA=y, which needs CONFIG_SATA=y
and CONFIG_AHCI=y for the uclass itself. A driver for the controller is needed
as well, such as CONFIG_AHCI_GENERIC, CONFIG_DWC_AHSATA or CONFIG_SATA_MV, or
CONFIG_SANDBOX_SATA for the emulator used above.

See also
--------

* :doc:`part<part>` for listing and querying partitions on any block device,
  not just a SATA one
* :doc:`read<read>` for reading blocks from a partition rather than from the
  start of the drive
* :doc:`write<write>` for writing blocks to a partition
* :doc:`scsi<scsi>` for the same set of sub-commands on a SCSI drive, which
  covers the SATA drives behind an AHCI controller driven as a SCSI one
* :doc:`ide<ide>` for the same set of sub-commands on an IDE drive, along with
  the reset which that interface provides
* :doc:`nvme<nvme>` for the same set of sub-commands on an NVMe namespace,
  along with the detail which that interface provides
* :doc:`usb<usb>` for the same set of sub-commands on a USB storage device,
  along with the enumeration of the bus it sits on
* :doc:`virtio<virtio>` for the same set of sub-commands on a virtio
  block-device
* :doc:`pvblock<pvblock>` for the same set of sub-commands on a para-virtual
  block device, which a hypervisor provides rather than the board
* :doc:`lsblk<lsblk>` for listing every block device the board has
* :doc:`blkcache<blkcache>` for the cache which sits in front of the reads
  these sub-commands do
