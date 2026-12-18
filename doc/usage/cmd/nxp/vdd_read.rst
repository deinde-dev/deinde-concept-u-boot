.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: vdd_read (command)

vdd_read command
================

Synopsis
--------

::

    vdd_read

Description
-----------

The vdd_read command reads the core supply voltage of an NXP QorIQ or
Layerscape SoC from the board's voltage monitor and shows it in millivolts.
It is the companion to :doc:`vdd_override<vdd_override>`, and the way to see
what the Voltage ID (VID) code settled on at start-up, or what an override
has achieved.

The reading comes from the monitor itself rather than from the value the
regulator was asked for, so it is the voltage the part is really running at,
to the resolution the monitor offers. Reaching the monitor means switching
the board's I2C multiplexer to its channel and, on a board with an IR36021,
finding the chip on the bus first; the channel is put back afterwards.

The command takes no arguments.

Example
-------

On an LS1046A QDS board::

    => vdd_read
    VID: Core voltage is at 1000 mV

Where the monitor cannot be reached the command says so and fails::

    => vdd_read
    VID: Couldn't read sensor abort VID adjustment

Configuration
-------------

The command is only available if CONFIG_VID=y.

Return value
------------

The return value $? is set to 0 (true) if the voltage is read, and to 1
(false) if the I2C multiplexer cannot be switched, if the voltage regulator
cannot be found on the bus, or if the monitor cannot be read.

See also
--------

* :doc:`vdd_override<vdd_override>` for setting the voltage this command
  reads back
* :doc:`pmbus<../pmbus>` for the telemetry of a PMBus regulator, which is
  where some of these boards take the reading from
* :doc:`temperature<../temperature>` for the die temperature, which the core
  voltage affects
