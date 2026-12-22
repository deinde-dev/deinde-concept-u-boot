.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hab_auth_img_or_fail (command)

hab_auth_img_or_fail command
============================

Synopsis
--------

::

    hab_auth_img_or_fail <addr> <length> [<ivt_offset>]

Description
-----------

The hab_auth_img_or_fail command authenticates an image exactly as
:doc:`hab_auth_img<hab_auth_img>` does, and hands the SoC back to the boot
ROM's failsafe routine if the image does not authenticate. The ROM then waits
for a signed image over USB, so a board which boots nothing else is left
recoverable rather than running unauthenticated code.

It is meant for a boot script on a closed device, where
:doc:`hab_auth_img<hab_auth_img>` leaves the decision about an image which
failed to the script, and this command does not: nothing after the
authentication runs.

The command refuses to do anything on a device which is still open, where
HAB authenticates nothing and the failsafe mode would be entered for an image
the SoC would have accepted anyway. It says so and returns an error.

On failure it reports the address and length of the image, so that a log of a
board which went into failsafe mode says which image was refused.

addr
    address in memory of the start of the image, in hex

length
    length of the image including the IVT and the CSF, in hex

ivt_offset
    offset of the IVT from the start of the image, in hex, worked out from the
    image where it is left out

Example
-------

This is a closed device which authenticates a kernel image and carries on::

    => hab_auth_img_or_fail 0x80800000 0x401020 0x400000

    Authenticate image from DDR location 0x80800000...

    Secure boot enabled

    HAB Configuration: 0xcc, HAB State: 0x99
    No HAB Events Found!

With an image whose signature does not match, the same device reports the HAB
events as :doc:`hab_status<hab_status>` describes and then names the image it
refused::

    authentication fail -> hab_auth_img_or_fail 0x80800000 0x401020

The prompt does not come back after that line: the boot ROM's failsafe routine
takes over and waits for a signed image over USB.

And this is an open device, where the command does nothing::

    => hab_auth_img_or_fail 0x80800000 0x401020 0x400000
    error: secure boot disabled

Configuration
-------------

The command is only available if CONFIG_IMX_HAB=y.

Return value
------------

The return value $? is set to 0 (true) if the image authenticates. It is set
to 1 (false) on a device which is still open. With fewer than two arguments
the usage message is shown. A device whose image fails to authenticate does
not reach the prompt at all, so there is no return value to read.

See also
--------

* :doc:`hab_auth_img<hab_auth_img>` for authenticating an image without
  falling back on the boot ROM
* :doc:`hab_failsafe<hab_failsafe>` for the boot ROM routine this command
  enters where an image is refused
* :doc:`hab_status<hab_status>` for the status and events this command reports
* :doc:`fuse<../fuse>` for the SEC_CONFIG fuse which decides whether this
  command does anything at all

doc/imx/habv4/ holds the guides for signing an image and closing a device.
