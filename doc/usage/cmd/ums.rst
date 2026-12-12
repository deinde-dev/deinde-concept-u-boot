.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ums (command)

ums command
===========

Synopsis
--------

::

    ums <dev> [<interface>] <devnum[:partnum]>[,<devnum[:partnum]>]...

Description
-----------

Use the USB Mass Storage class (also known as UMS) to make accessible a U-Boot
block device (fully or with :ref:`U-Boot's partition syntax <partitions>`)
to a USB host and to enable file transfers. U-Boot, the USB device, acts as a
simple external hard drive plugged on the host USB port.

This command "ums" stays in the USB's treatment loop until user enters Ctrl-C.
Where CONFIG_CMD_UMS_ABORT_KEYED=y, any key ends it as well.

dev
    USB gadget device number

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)
    defaults is "mmc"

devnum
    device number for selected interface

partnum
    partition number or 0 to expose all partitions, defaults to 0

Several devices, separated by commas, may be given in place of one. Each
becomes a logical unit (LUN) of the same USB device, numbered from 0 in the
order it is listed, so that a host sees them as separate disks. They all use
the same interface.

The command shows the LUN it sets up for each device, with the sector at which
that LUN starts and the number of sectors it holds.

Example
-------

This exports the whole of an 8GiB SD card, then ends on Ctrl-C::

    => ums 0 mmc 0
    UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count 0x1000000
    CTRL+C - Operation aborted

This exports that card and a 4GiB eMMC at once, as two LUNs::

    => ums 0 mmc 0,1
    UMS: LUN 0, dev mmc 0, hwpart 0, sector 0x0, count 0x1000000
    UMS: LUN 1, dev mmc 1, hwpart 0, sector 0x0, count 0x800000

This exports the second partition of a USB stick, so that the host sees that
partition alone rather than the whole device::

    => ums 0 usb 1:2
    UMS: LUN 0, dev usb 1, hwpart 0, sector 0x100000, count 0x700000

Configuration
-------------

The ums command is only available if CONFIG_CMD_USB_MASS_STORAGE=y
which depends on CONFIG_USB_GADGET_DOWNLOAD and CONFIG_BLK.

Return value
------------

The return value $? is set to 0 (true) when the USB stack was successfully
started and interrupted, with Ctrl-C or after USB cable issue (detection
timeout or cable removal).

If an error occurs, the return value $? is set to 1 (false).

See also
--------

* :doc:`usb<usb>` for finding and reading the storage devices which this
  command exports to a host
* :doc:`usbboot<usbboot>` for loading and starting an image held on a USB
  storage device
* :doc:`part<part>` for listing the partitions a device offers
* :doc:`fastboot<fastboot>` for the other way of talking to a host over USB,
  where the host sends images rather than reading blocks
* :doc:`dfu<dfu>` for letting a host write named areas of a medium over USB,
  rather than exporting raw blocks for it to use as a disk
* :doc:`thordown<thordown>` for Tizen's protocol, which writes the same named
  areas as a batch
* :doc:`sdp<sdp>` for the i.MX boot ROM's protocol, which downloads an image
  into memory and jumps to it
* :doc:`rkmtd<rkmtd>` for making a block device out of the Rockchip boot
  blocks of a NAND chip, so that this command can export them
* :doc:`rockusb<rockusb>` for exporting a block device with Rockchip's own
  protocol, which its host tools expect
