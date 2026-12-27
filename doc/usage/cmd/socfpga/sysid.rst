.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: sysid (command)

sysid command
=============

Synopsis
--------

::

    sysid

Description
-----------

The sysid command shows the identity of an Altera (now Intel) FPGA system, as
recorded by the System ID Peripheral which Platform Designer places in the
system. The peripheral holds two read-only 32-bit registers: an identifier
chosen by the designer and the time at which the system was generated,
expressed as a count of seconds since 1 January 1970.

The command shows the identifier in hex and the generation time as a date, so
that a board can be matched against the hardware design programmed into it. A
U-Boot built for one system runs on another only if the two agree, since the
peripheral addresses in the devicetree come from the design.

The same line is shown at boot, by an EVT_SHOW_BOARD_INFO spy, so the command is
mostly a way of looking at it again once the console has scrolled.

The command takes no arguments and the identity cannot be changed: it is fixed
when the FPGA image is generated.

The device is found through the misc uclass, the first device of which is
used. On the Nios-II boards which carry this peripheral the System ID
Peripheral is the only misc device, since the other devices of the system each
have a uclass of their own.

Example
-------

This shows the identity of a system generated on 25 March 2015::

    => sysid
    SYSID: 1a2b3c4d, Wed Mar 25 11:17:04 2015

Configuration
-------------

The command is only available if CONFIG_ALTERA_SYSID=y, which also builds the
driver for the peripheral. There is no separate option for the command.

Return value
------------

The return value $? is always 0 (true). Where the peripheral is missing from
the devicetree, or the read fails, nothing is shown and the command still
succeeds.

See also
--------

* :doc:`misc<../misc>` for reading the same registers through the misc uclass
* :doc:`fpga<../fpga>` for programming an FPGA image, which decides what the
  system ID reports
* :doc:`mac<../mac>` for board identity held in an EEPROM, which can be written
  as well as read
