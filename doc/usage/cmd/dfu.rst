.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dfu (command)

dfu command
===========

Synopsis
--------

::

    dfu <USB_controller> [<interface> <dev>] [<timeout>] [list]
    dfu tftp [<interface> <dev>] [<addr>]

Description
-----------

The dfu command turns U-Boot into a USB Device Firmware Upgrade (DFU) class
device, so that a host can read and write the mediums the board exposes. The
exposed areas, called alt settings, come from the *dfu_alt_info* environment
variable; see :doc:`../dfu` for its syntax, the mediums it can name and the
host side of a session.

The command runs until the host sends a DFU detach request or Ctrl-C is
pressed. With *list* as the last word it only shows the alt settings it would
expose and returns at once, which is the way to check *dfu_alt_info* before
starting a transfer.

USB_controller
    USB gadget controller number, usually 0

interface
    medium holding the firmware (mmc, mtd, nand, ram, scsi, sf or virt). With
    no interface given, *dfu_alt_info* must name the interface and device for
    each group of alt settings itself

dev
    device number within the interface

timeout
    seconds to wait for the host to start a session before giving up. This is
    only available with CONFIG_DFU_TIMEOUT=y and must be left out otherwise,
    since the command would read it as the device number

addr
    address holding a FIT image, for the *tftp* form

The *tftp* form takes the update over TFTP rather than USB, using the same
alt settings to decide where each image goes. It needs CONFIG_DFU_TFTP=y.

Example
-------

This exposes part of sandbox's emulated SPI flash, whose test devicetree
provides a 2MB chip::

    => setenv dfu_alt_info "u-boot raw 0x100000 0x100000;env raw 0x200000 0x10000"
    => dfu 0 sf 0:0 list
    SF:    Detected m25p16 with page size 256 Bytes, erase size 64 KiB, total 2 MiB
    DFU alt settings list:
    dev: SF alt: 0 name: u-boot layout: RAW_ADDR
    dev: SF alt: 1 name: env layout: RAW_ADDR

Starting the gadget needs a USB device controller, which sandbox does not
have::

    => dfu 0 sf 0:0
    udc_device_get_by_index() No USB device found
      run_usb_dnl_gadget() udc_device_get_by_index failed

Configuration
-------------

The command is only available if CONFIG_CMD_DFU=y. At least one backend must
be enabled as well, out of CONFIG_DFU_MMC, CONFIG_DFU_MTD, CONFIG_DFU_NAND,
CONFIG_DFU_RAM, CONFIG_DFU_SCSI, CONFIG_DFU_SF and CONFIG_DFU_VIRT, or no
interface can be named.

Return value
------------

The return value $? is 0 (true) if the alt settings were listed, or if a DFU
session ran and ended normally. It is 1 (false) if *dfu_alt_info* is missing or
does not match the device, or if the USB gadget cannot be started.

See also
--------

* :doc:`../dfu` for the DFU feature itself: *dfu_alt_info*, the mediums and
  the dfu-util commands which drive a session from the host
* :doc:`thordown<thordown>` for Tizen's download protocol, which uses the
  same alt settings but lets the host drive the session
* :doc:`fastboot<fastboot>` for the Android way of taking images from a host
  over USB
* :doc:`ums<ums>` for exporting a block device to a host instead, so that the
  host decides what to write
* :doc:`sdp<sdp>` for the i.MX boot ROM's protocol, which writes to memory
  rather than to a medium
* :doc:`rockusb<rockusb>` for the Rockchip boot ROM's protocol, which lets the
  host write raw blocks of a medium
* :doc:`sf<sf>` and :doc:`mtd<mtd>` for reading and writing the same flash
  from U-Boot itself
* :doc:`stm32prog<stm32mp/stm32prog>` for the STM32MP update session, which
  builds its alt settings from a layout the host sends rather than from
  *dfu_alt_info*
