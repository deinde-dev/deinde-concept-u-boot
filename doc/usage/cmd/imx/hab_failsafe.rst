.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hab_failsafe (command)

hab_failsafe command
====================

Synopsis
--------

::

    hab_failsafe

Description
-----------

The hab_failsafe command calls the failsafe routine of the High Assurance Boot
(HABv4) engine in the boot ROM of an i.MX SoC. The routine does not return:
the ROM takes the SoC over and waits for a signed image over USB, which is the
same serial-download mode the ROM enters when it finds nothing to boot.

This is the recovery path of a closed device. U-Boot itself cannot load an
unsigned image there, so a board whose only image fails to authenticate has
nowhere else to go, and the failsafe routine leaves it reachable from a host
running NXP's uuu or imx_usb_loader.

The command takes no arguments and prints nothing of its own. It is the same
routine which :doc:`hab_auth_img_or_fail<hab_auth_img_or_fail>` enters where
an image is refused, offered on its own so that a board can be put into
serial-download mode deliberately.

Example
-------

This enters serial-download mode. U-Boot prints nothing further and the host
sees the SoC's USB device appear::

    => hab_failsafe

Configuration
-------------

The command is only available if CONFIG_IMX_HAB=y.

Return value
------------

The command does not return, so there is no return value to read. The usage
message is shown if any argument is given.

See also
--------

* :doc:`hab_auth_img_or_fail<hab_auth_img_or_fail>` for the command which
  enters this routine by itself where an image is refused
* :doc:`hab_status<hab_status>` for the events which say why an image was
  refused, which is worth reading before entering failsafe mode
* :doc:`esbc_halt<../nxp/esbc_halt>` for stopping an NXP QorIQ or Layerscape
  board which fails secure boot, which spins the core instead

doc/imx/habv4/ holds the guides for signing an image and closing a device.
