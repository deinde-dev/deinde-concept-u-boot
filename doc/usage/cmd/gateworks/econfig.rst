.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: econfig (command)

econfig command
===============

Synopsis
--------

::

    econfig list
    econfig save
    econfig <name>
    econfig <name> <value>

Description
-----------

The econfig command shows and changes the peripheral-configuration bits held
in the board EEPROM of a Gateworks Ventana board. Each bit says whether a
peripheral is fitted, and ft_board_setup() removes the devicetree node of
every peripheral whose bit is clear, so that Linux does not see hardware the
board does not have. Setting the environment variable *fdt_noconfig* turns
that removal off and leaves the devicetree alone.

The bits are named after the peripheral they cover: eth0, usb0, usb1, mmc0,
mmc1, mmc2 and mmc3. A node is found by the devicetree alias of the same
name, except for eth0, whose alias is ethernet0.

The command works on a copy of the bits taken from the EEPROM the first time
it runs, so showing or setting a bit touches nothing but that copy. Only
*save* writes it back, with a fresh checksum, and only then does the
devicetree fixup of the next boot see the change.

econfig list
~~~~~~~~~~~~

This shows every bit, each as its name and 1 or 0.

econfig save
~~~~~~~~~~~~

This writes the bits and the new checksum to the EEPROM.

econfig <name>
~~~~~~~~~~~~~~

This shows one bit, in the same form as the listing.

econfig <name> <value>
~~~~~~~~~~~~~~~~~~~~~~

This sets one bit. Any non-zero value enables the peripheral and 0 disables
it.

name
    name of the configuration bit, as shown by *econfig list*

value
    new value, in decimal; 0 disables the peripheral and anything else
    enables it

Example
-------

This is a GW54xx with no second USB port and only one microSD socket fitted.
The output is derived from the code rather than captured, since these boards
cannot be run in a test lab::

    => econfig list
    eth0: 1
    usb0: 1
    usb1: 0
    mmc0: 1
    mmc1: 0
    mmc2: 0
    mmc3: 0
    => econfig usb1
    usb1: 0

Enabling a peripheral takes two commands, since nothing reaches the EEPROM
until the configuration is saved::

    => econfig usb1 1
    Enabled usb1
    => econfig save
    Config saved to EEPROM

A name which is not one of the bits is refused::

    => econfig eth1
    invalid config: eth1

Configuration
-------------

The command is available if CONFIG_CMD_EECONFIG=y, which can only be set on a
Gateworks Ventana board. It is not set by either Ventana defconfig, so the
command has to be turned on to use it.

Return value
------------

The return value $? is 0 (true) when a bit is shown, changed or saved. It is
1 (false) when the name is not one of the bits, which the command reports as
*invalid config: <name>*, and when the EEPROM write fails, which it reports
as *EEPROM: Failed updating config* or *EEPROM: Failed updating checksum*.
The usage message is shown when no sub-command is given.

See also
--------

* :doc:`gsc<../gsc>` for the Gateworks System Controller, which holds the
  board EEPROMs this command reads
* :doc:`fsa<fsa>` for the EEPROMs of a Flexible Socket Adapter, which carry a
  configuration of their own
* :doc:`eeprom<../eeprom>` for reading and writing an EEPROM a byte at a time
* :doc:`fdt<../fdt>` for examining the devicetree these bits change
