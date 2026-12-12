.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: sdp (command)

sdp command
===========

Synopsis
--------

::

    sdp <USB_controller>

Description
-----------

The sdp command turns U-Boot into a Serial Download Protocol target, the
protocol which the boot ROM of NXP's i.MX SoCs speaks over USB. A host can
then write an image into memory and jump to it, using the same tooling it
would use to recover a board whose firmware is missing.

SDP is a USB HID protocol, so the host needs no driver of its own. The host
side is normally the imx_usb_loader tool, which reads an i.MX image header or
a U-Boot legacy image header to work out where each file goes; see
doc/imx/misc/sdp.txt for its configuration files.

USB_controller
    USB gadget controller number, usually 0

The command takes the image at the address the host asks for, or at
CONFIG_SDP_LOADADDR where the host leaves the choice to the target. It
normally does not return: a jump request hands control to the downloaded
image, so the prompt does not come back.

SPL can run the same protocol by itself, which is how a board with no
firmware at all is brought up; that is CONFIG_SPL_USB_SDP_SUPPORT rather than
this command.

Example
-------

This downloads a script and runs it, on an i.MX6 board with the host running
'imx_usb script.scr'::

    => sdp 0
    SDP: initialize...
    SDP: handle requests...
    Downloading file of size 512 to 0x10000000... done
    Jumping to 0x10000000

Sandbox has no USB device controller, so the command gets no further than
looking for one::

    => sdp 0
    udc_device_get_by_index() No USB device found

Configuration
-------------

The command is only available if CONFIG_CMD_USB_SDP=y, which needs
CONFIG_USB_GADGET_DOWNLOAD=y and selects CONFIG_USB_FUNCTION_SDP=y.
CONFIG_SDP_LOADADDR gives the address used when the host names none.

Return value
------------

The return value $? is 1 (false) when the USB gadget cannot be started or the
session ends without a jump. A successful download ends in a jump to the
image, so the command does not return a value at all in that case.

See also
--------

* :doc:`dfu<dfu>` for the standard USB protocol for writing named areas of a
  medium, which is what a board with working firmware normally uses
* :doc:`thordown<thordown>` for Tizen's protocol, which writes the same named
  areas as a batch
* :doc:`fastboot<fastboot>` for the Android protocol, which also takes images
  from a host over USB
* :doc:`ums<ums>` for exporting a block device to the host instead, so that
  the host decides what to write
* :doc:`rockusb<rockusb>` for the equivalent protocol on Rockchip SoCs, which
  exports blocks rather than taking an image into memory
* :doc:`loady<loady>` for downloading an image over a serial line rather than
  USB
