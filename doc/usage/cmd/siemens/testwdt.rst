.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: testwdt (command)

testwdt command
===============

Synopsis
--------

::

    testwdt

Description
-----------

The testwdt command sends U-Boot into an endless loop on a Siemens AM335x
board, so that the board's watchdog can be seen to reset it. It prints a
line saying what it is about to do and then spins for ever.

Nothing breaks the loop. It does not look at the console, so Ctrl-C cannot
stop it, and the command never returns. Whether the board comes back depends
on its watchdog: the AM335x's own WDT1 is stopped during start-up by
early_system_init(), and these boards do not enable CONFIG_HW_WATCHDOG, so a
reset comes from an external watchdog where the board has one, and otherwise
the board stays in the loop until it is reset by hand.

The command reads no argument and ignores any it is given.

Example
-------

Two blank lines follow the message as well::

    => testwdt



     Go into infinite loop

Configuration
-------------

The command is built with the common Siemens AM335x board code, outside xPL,
so every board which uses that code has it: draco-thuban_defconfig,
draco-rastaban_defconfig, draco-etamin_defconfig, pxm2_defconfig and
rut_defconfig. There is no CONFIG option of its own.

Return value
------------

The command does not return, so there is no return value to read.

See also
--------

* :doc:`dfubutton<dfubutton>` for another command the same board code
  provides
* :doc:`draco_led<draco_led>` for the LEDs on those boards
* :doc:`wdt<../wdt>` for the generic watchdog command, which can start and
  stop a watchdog device and expire it without hanging U-Boot
* :doc:`reset<../reset>` for resetting the board the ordinary way
