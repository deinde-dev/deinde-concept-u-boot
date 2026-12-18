.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: switch_rst (command)

switch_rst command
==================

Synopsis
--------

::

    switch_rst

Description
-----------

The switch_rst command pulses the reset line of the Ethernet part of a
Siemens board, so that it starts again from its default configuration. Two
boards define a command of this name, each resetting its own device:

Capricorn
    the Ethernet PHY, on GPIO 3

draco, rastaban and etamin
    the SMSC LAN9303 three-port switch, on GPIO 88

Both drive the line low, wait 200us and drive it high again, which is the
active-low reset pulse the devices ask for. Neither reads an argument nor
prints anything, so any words given are ignored, and the command is
repeatable, so pressing Enter after it pulses the line again.

The pin is claimed as an output and not released afterwards, so it stays
owned by the command and keeps the level it was left at.

The command does not reprogram the device it resets, nor does it tell U-Boot's
network stack that the link has gone; use it before the first network command
of a session rather than part-way through one.

Example
-------

The command prints nothing, so only the result says it ran::

    => switch_rst
    => echo $?
    0

Configuration
-------------

On the Capricorn boards the command is built with the rest of the board code,
outside xPL; capricorn_cxg3_defconfig is the only defconfig for them. On the
draco boards it needs the Ethernet support which drives the switch, either
CONFIG_DRIVER_TI_CPSW=y or both CONFIG_USB_ETHER=y and
CONFIG_USB_MUSB_GADGET=y, and all three of draco-thuban_defconfig,
draco-rastaban_defconfig and draco-etamin_defconfig set the first of those.
The pxm2 and rut boards share the common AM335x board code but not this
command.

There is no CONFIG option of its own.

Return value
------------

The return value $? is always 0 (true). The command does not check that the
pin exists, so it is 0 even where the GPIO cannot be claimed.

See also
--------

* :doc:`usrbutton<usrbutton>` for the service button on the Capricorn board
* :doc:`ddr_si<ddr_si>` for the DDR signal-integrity test on the same board
* :doc:`gpio<../gpio>` for driving the reset line by hand
* :doc:`mii<../mii>` for reading the PHY's registers once it has restarted
* :doc:`net<../net>` for listing the Ethernet devices
