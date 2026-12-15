.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: b53_reg (command)

b53_reg command
===============

Synopsis
--------

::

    b53_reg read <mdioname> <page> <offset> <width>
    b53_reg write <mdioname> <page> <offset> <width> <value>

Description
-----------

The b53_reg command reads and writes the registers of a Broadcom BCM53xx
(RoboSwitch) Ethernet switch, such as the BCM53125. The switch sits on an MDIO
bus and answers at a pseudo-PHY address, where its registers are reached a page
at a time rather than as a flat set of 32 PHY registers.

mdioname
    name of the MDIO bus the switch is on, as the *mdio* command lists it.
    With a legacy MII driver this is the name of the Ethernet device, for
    example 'ethernet@1c50000'.

page
    register page, in hex

offset
    register offset within the page, in hex

width
    register width in bits, in decimal. The switch has registers of 8, 16, 32,
    48 and 64 bits, and the width given must be the width of the register
    named.

value
    value to write, in hex

A read shows the page, the offset and the value, with the value printed to the
width asked for. A write shows nothing.

The command talks to the switch directly, so it reports whatever the hardware
holds. It does not go through the switch driver, and a write is not reflected
in the driver's own state.

Example
-------

This reads the port-override register of the switch on a Lamobo R1, which the
driver sets when it brings the CPU port up: the port is overridden (0x80) as a
full-duplex (0x02) gigabit (0x08) link (0x01)::

    => b53_reg read ethernet@1c50000 0 0e 8
    page=0x00, offset=0x0e, value=0x8b

This reads the 16-bit port-VLAN mask of port 0, which the driver sets to the
port itself and the CPU port::

    => b53_reg read ethernet@1c50000 31 0 16
    page=0x31, offset=0x00, value=0x0101

This disables reception on port 1 by setting bit 0 of its control register::

    => b53_reg write ethernet@1c50000 0 01 8 1

Where the bus name is wrong, the command says so::

    => b53_reg read mdio 0 0e 8
    unable to find MDIO bus: mdio

Configuration
-------------

The command is only available if CONFIG_B53_SWITCH=y.

Return value
------------

The return value $? is set to 0 (true) if the register is read or written. If
the MDIO bus cannot be found, the width is not one the switch has, or the
transfer fails, the return value $? is set to 1 (false).

See also
--------

* :doc:`mvsw_reg<mvsw_reg>` for the same job on a Marvell switch, whose
  registers are reached by device address rather than by page
* :doc:`ethsw<ethsw>` for switches which U-Boot drives through a switch
  command rather than by register
* :doc:`mii<mii>` for the ordinary PHY registers on the same MDIO bus
* :doc:`mdio<mdio>` for reaching those registers through the driver-model
  MDIO uclass
