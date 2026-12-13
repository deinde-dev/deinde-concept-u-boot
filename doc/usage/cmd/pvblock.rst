.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: pvblock (command)

pvblock command
===============

Synopsis
--------

::

    pvblock info
    pvblock device [<dev>]
    pvblock part [<dev>]
    pvblock read <addr> <blk#> <cnt>
    pvblock write <addr> <blk#> <cnt>

Description
-----------

The pvblock command provides access to the para-virtual block devices which
something outside U-Boot offers, normally a hypervisor. On a Xen guest these
are the virtual block devices which the back-end domain exports, so the
command reaches a real disk without U-Boot driving the controller itself.

It lists the devices, selects the one which later sub-commands work on, shows
its partitions and copies raw blocks between the device and memory. Those
sub-commands and their output are shared with ide, nvme, sata, scsi, usb and
virtio.

Unlike those commands there is no sub-command which looks for devices: a guest
is told what it has when it starts, so the devices are there before the first
sub-command runs.

dev
    device number, counted from 0 in the order the devices are found

addr
    memory address to read into or write from

blk#
    first block to transfer, numbered from 0

cnt
    number of blocks to transfer

pvblock info
~~~~~~~~~~~~

This lists the devices, giving the vendor, revision and product the device
reports, its type and its capacity. Nothing is printed when no device is
present.

pvblock device
~~~~~~~~~~~~~~

With no argument this shows the current device; with one it makes that device
current. The read, write and part sub-commands all work on the current device.

pvblock part
~~~~~~~~~~~~

This prints the partition table of the given device, or of every device when
none is given.

pvblock read
~~~~~~~~~~~~

This reads cnt blocks starting at block blk# into memory at addr.

pvblock write
~~~~~~~~~~~~~

This writes cnt blocks from memory at addr to the device, starting at block
blk#.

The shared code behind these sub-commands also accepts an erase, which the
help text does not mention. A para-virtual device has no erase operation, so
it reports -38 (-ENOSYS) in place of the number of blocks erased.

Example
-------

Sandbox has an emulated para-virtual block device held in memory, so the
output below is from a sandbox run.

The listing shows the device the emulator provides::

    => pvblock info
    Device 0: Vendor: Sandbox Rev: 1 Prod: Virtual disk
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)

Asking for the current device names the interface as well; selecting one says
that it is now current::

    => pvblock device

    pvblock device 0: Vendor: Sandbox Rev: 1 Prod: Virtual disk
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)
    => pvblock device 0

    Device 0: Vendor: Sandbox Rev: 1 Prod: Virtual disk
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)
    ... is now current device

The emulated device has no partition table, so the listing reports that and
still succeeds::

    => pvblock part

    no pvblock partition table available
    => echo $?
    0

Each transfer says what it is about to do, then how it went. Here two blocks
are written and read back::

    => mw 100000 12345678 4
    => pvblock write 100000 100 2

    pvblock write: device 0 block # 256, count 2 ... 2 blocks written: OK
    => pvblock read 200000 100 2

    pvblock read: device 0 block # 256, count 2 ... 2 blocks read: OK
    => md 200000 4
    00200000: 12345678 12345678 12345678 12345678  xV4.xV4.xV4.xV4.

A transfer which runs off the end of the device fails. The emulator refuses it
outright, so the error code appears where the number of blocks belongs::

    => pvblock read 100000 fff 2

    pvblock read: device 0 block # 4095, count 2 ... -22 blocks read: ERROR
    => echo $?
    1

Asking for a device which is not there says so::

    => pvblock device 99

    Device 99: unknown device
    => echo $?
    1

Return value
------------

The return value $? is 0 (true) if the sub-command succeeds and 1 (false) if
it fails, if the sub-command is not recognised or if its arguments are wrong.

A transfer succeeds only when every block asked for is transferred, the number
done being shown before the verdict. Where the device fails the transfer
outright that number is the negative error code rather than a block count.

Note that 'pvblock info' returns 0 even when no device is present, and so does
'pvblock part', which reports a missing partition table rather than failing.

Configuration
-------------

The command is only available if CONFIG_CMD_PVBLOCK=y, which needs
CONFIG_PVBLOCK=y for the uclass itself. A back end is needed as well, either
CONFIG_PVBLOCK_XEN for the Xen front end or CONFIG_PVBLOCK_SANDBOX for the
emulator used above.

See also
--------

* :doc:`part<part>` for listing and querying partitions on any block device,
  not just a para-virtual one
* :doc:`read<read>` for reading blocks from a partition rather than from the
  start of the device
* :doc:`write<write>` for writing blocks to a partition
* :doc:`sata<sata>` for the same set of sub-commands on a SATA drive, along
  with the init and stop which that interface provides
* :doc:`scsi<scsi>` for the same set of sub-commands on a SCSI drive, along
  with the erase which that interface provides
* :doc:`ide<ide>` for the same set of sub-commands on an IDE drive, along with
  the reset which that interface provides
* :doc:`nvme<nvme>` for the same set of sub-commands on an NVMe namespace,
  along with the detail which that interface provides
* :doc:`usb<usb>` for the same set of sub-commands on a USB storage device,
  along with the enumeration of the bus it sits on
* :doc:`virtio<virtio>` for the same set of sub-commands on a virtio
  block-device, which is the other interface a guest is given rather than
  drives itself
* :doc:`lsblk<lsblk>` for listing every block device the board has
