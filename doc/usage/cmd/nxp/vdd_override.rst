.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: vdd_override (command)

vdd_override command
====================

Synopsis
--------

::

    vdd_override <millivolts>

Description
-----------

The vdd_override command sets the core supply voltage of an NXP QorIQ or
Layerscape SoC, overriding the value its VID fuses ask for. U-Boot reads
those fuses at start-up and programs the board's voltage regulator to match,
which is what Voltage ID (VID) is for; this command repeats that with a
value of its own, for measuring a part outside its fused operating point.

The voltage is given in whole millivolts and has to lie between the limits
the board sets, which are 819 mV to 1212 mV on most QDS and RDB boards and
775 mV to 855 or 925 mV on the LX2160A and LX2162A boards. A value outside
those limits is refused and the fused voltage is programmed instead.

A value of zero means 'no override': the command then looks at the
environment variable named by CONFIG_VID_FLS_ENV, and failing that uses the
fused voltage.

Where the board reads its voltage back rather than commanding it outright,
the regulator is stepped towards the target and the voltage finally reached
is reported, which can differ from the value asked for by one step.

millivolts
    the core voltage to program, in decimal. Zero means the fused voltage,
    or whatever the override environment variable holds

Example
-------

Raising the core voltage on an LS1046A QDS board::

    => vdd_override 1050
    VID: Core voltage after adjustment is at 1046 mV

A value outside the board's limits is reported and the fused voltage is
programmed::

    => vdd_override 2000
    VID: Invalid VDD value.
    VID: Core voltage after adjustment is at 1000 mV

Configuration
-------------

The command is only available if CONFIG_VID=y.

Return value
------------

The return value $? is set to 0 (true) if the regulator is programmed, and
to 1 (false) if the voltage monitor cannot be found or read, or if the
regulator does not reach the target. It is also set to 1, with the usage
message shown, when no voltage is given or the voltage is not a number.

See also
--------

* :doc:`vdd_read<vdd_read>` for reading the core voltage back without
  changing it
* :doc:`pmbus<../pmbus>` for talking to a PMBus regulator register by
  register, which is how some of these boards set the voltage
* :doc:`regulator<../regulator>` for regulators which driver model manages,
  rather than this board-specific code
