.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mux (command, P1010RDB)

mux command
===========

Synopsis
--------

::

    mux ifc
    mux sdhc

Description
-----------

The mux command of the NXP P1010RDB points the pins which the Integrated
Flash Controller (IFC) and the SD/MMC controller share at one of the two, so
that a board booted from NOR flash can be made to read the SD card, or the
other way about. This is the board's own command and has nothing to do with
the generic :doc:`mux<../mux>` command, which drives the mux controllers
driver model knows about.

The pins are owned by the IFC or by the SDHC controller, not by both, because
the SoC's PMUXCR register and a PCA9557 I2C expander on the board select
between them together. The command writes both: the expander switches the
board's buffers and PMUXCR switches the SoC's pins.

ifc
    give the pins to the Integrated Flash Controller, which the NOR and NAND
    flash hang off

sdhc
    give the pins to the SD/MMC controller, and enable its signals in PMUXCR

The devicetree and the drivers are not told, so a controller which has lost
its pins keeps its devices. Probe the bus which has just been given the pins
before using it, and expect the other one to stop answering.

The board makes the same choice at start-up, from the *esdhc* and *ifc*
settings in the hwconfig environment variable, so the command is for changing
it afterwards.

Example
-------

This hands the shared pins to the SD/MMC controller. Neither form prints
anything of its own::

    => mux sdhc

A bus_type which is neither ifc nor sdhc shows the usage message::

    => mux spi
    mux - configure multiplexing pin for IFC/SDHC bus in runtime

    Usage:
    mux bus_type (e.g. mux sdhc)

Configuration
-------------

The command has no CONFIG of its own. It is built from the board's own
directory, so it is present on every P1010RDB build apart from the xPL ones.

Return value
------------

The return value $? is set to 0 (true) when the pins are switched, and to 1
(false) when the command shows the usage message or when the expander cannot
be reached on the I2C bus, which the command reports as *config_board_mux:
Cannot find udev for a bus 0*.

See also
--------

* :doc:`mux<../mux>` for the generic command of the same name, which shows and
  sets the mux controllers of driver model
* :doc:`pinmux<../pinmux>` for the pin multiplexing an SoC sets up from its
  devicetree
* :doc:`mmc<../mmc>` for the SD/MMC controller which this command can give the
  pins to
