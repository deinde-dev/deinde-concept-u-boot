.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: thordown (command)

thordown command
================

Synopsis
--------

::

    thordown <USB_controller> <interface> <dev>

Description
-----------

The thordown command turns U-Boot into a Tizen 'THOR' download target, so
that a host can flash one or more images in a single batch. It uses the same
alt settings as :doc:`dfu<dfu>`, read from the *dfu_alt_info* environment
variable, to decide where each image in the batch goes; see :doc:`../dfu` for
the syntax of that variable and the mediums it can name.

Unlike the dfu command, which exposes the alt settings and waits for the host
to pick one, THOR has the host drive the session: it sends a request, then the
images, and finally asks the target to reboot. The command therefore runs the
*reset* command when the session ends, unless CONFIG_THOR_RESET_OFF=y, in
which case it returns to the prompt.

USB_controller
    USB gadget controller number, usually 0

interface
    medium holding the firmware (mmc, mtd, nand, ram, scsi, sf or virt)

dev
    device number within the interface

All three arguments are needed; unlike dfu, the interface and device cannot be
left to *dfu_alt_info*.

The host side is the lthor tool, which comes with Tizen. Its protocol is not
documented in the U-Boot source.

Example
-------

Sandbox has no USB device controller, so the command gets as far as setting up
the alt settings and then stops::

    => setenv dfu_alt_info "u-boot raw 0x100000 0x100000"
    => thordown 0 sf 0:0
    TIZEN "THOR" Downloader
    SF:    Detected m25p16 with page size 256 Bytes, erase size 64 KiB, total 2 MiB
    udc_device_get_by_index() No USB device found
            do_thor_down() USB init failed: -19

On a board with a gadget controller the command waits for the host instead,
and lthor then sends the images.

Configuration
-------------

The command is only available if CONFIG_CMD_THOR_DOWNLOAD=y, which needs
CONFIG_USB_GADGET_DOWNLOAD=y. CONFIG_THOR_RESET_OFF=y stops the command
resetting the board when the host asks it to.

Return value
------------

The return value $? is 0 (true) if a session ran and ended normally. It is 1
(false) if *dfu_alt_info* is missing or does not match the device, if the USB
gadget cannot be started, or if the session fails part way through.

See also
--------

* :doc:`dfu<dfu>` for the DFU protocol, which exposes the same alt settings
  one at a time and lets the host choose
* :doc:`../dfu` for *dfu_alt_info* and the mediums the images can be written
  to
* :doc:`fastboot<fastboot>` for the Android protocol, which also takes images
  from a host over USB
* :doc:`sdp<sdp>` for the i.MX boot ROM's protocol, which writes to memory
  rather than to a medium
* :doc:`ums<ums>` for exporting a block device to the host instead, so that
  the host decides what to write
