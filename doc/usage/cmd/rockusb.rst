.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: rockusb (command)

rockusb command
===============

Synopsis
--------

::

    rockusb <USB_controller> <devtype> <dev[:part]>

Description
-----------

The rockusb command turns U-Boot into a Rockusb target, the protocol which the
boot ROM of Rockchip SoCs speaks over USB. A host can then read and write the
blocks of one of the board's storage devices, which is how firmware is written
to a board whose own U-Boot cannot yet reach the medium.

The host side is normally rkdeveloptool or Rockchip's upgrade_tool. Neither
needs a driver: the gadget presents a vendor-specific interface, class 0xff,
and the board appears with Rockchip's USB vendor id 0x2207. See
doc/README.rockusb for the host commands which are supported and what each one
does.

The command takes a block device rather than a medium of its own, so anything
U-Boot can see can be exported, including the virtual device which
:doc:`rkmtd<rkmtd>` makes out of the Rockchip boot blocks of a NAND chip.

USB_controller
    USB gadget controller number, usually 0

devtype
    device type holding the blocks to export, such as mmc or rkmtd

dev
    device number

part
    partition number; the gadget takes the whole device when none is given

Neither the device type nor the device number is looked at while the command
starts. They are recorded for the gadget, which finds the device when the host
first asks for a transfer and reports *invalid device* then if it cannot.

The command does not return while the session is running: it hands each USB
interrupt to the gadget until the host detaches or Ctrl-C is pressed.

Example
-------

This example is derived from the code rather than captured, since sandbox has
no USB device controller. It shows a Firefly-RK3288 exporting its eMMC, with
rkdeveloptool on the host reading the chip version and the flash id::

    => rockusb 0 mmc 0
    read chip version: 320A20140813V200
    read storage id

The boot blocks of a raw NAND chip are reached through an rkmtd device
instead, since their layout is not a partition table the host would
understand::

    => rkmtd bind 0
    => rockusb 0 rkmtd 0

Sandbox has no controller, so the command gets no further than looking for
one::

    => rockusb 0 mmc 0
    udc_device_get_by_index() No USB device found
    USB init failed: -19

Configuration
-------------

The command is only available if CONFIG_CMD_ROCKUSB=y, which needs
CONFIG_USB_FUNCTION_ROCKUSB=y. That in turn needs CONFIG_USB_GADGET_DOWNLOAD=y
and is offered on Rockchip boards and on sandbox.

Return value
------------

The return value $? is 0 (true) when the session ends because the host
detached or Ctrl-C was pressed. It is 1 (false) if the USB controller cannot
be found, if the gadget cannot be registered, or if the board reports that no
USB cable is connected.

A command line with fewer than three arguments, or more, shows the usage
message instead.

See also
--------

* :doc:`rkmtd<rkmtd>` for making a block device out of the Rockchip boot
  blocks of a NAND chip, which is the device this command usually exports
* :doc:`ums<ums>` for exporting a block device with the standard USB
  mass-storage protocol, which needs no Rockchip tooling on the host
* :doc:`dfu<dfu>` for letting a host write named areas of a medium over USB,
  rather than raw blocks
* :doc:`sdp<sdp>` for the i.MX boot ROM's protocol, which downloads an image
  into memory and jumps to it
