.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mvsw_reg (command)

mvsw_reg command
================

Synopsis
--------

::

    mvsw_reg read <ethname> <phyaddr> <port> <reg>
    mvsw_reg write <ethname> <phyaddr> <port> <reg> <value>

Description
-----------

The mvsw_reg command reads and writes the registers of a Marvell 88E6352
Ethernet switch. The switch is reached over an MDIO bus through its SMI
interface: the command writes the register it wants to the switch's command
register, waits for the interface to go idle and then reads or writes the data
register.

ethname
    name of the MDIO bus the switch is on, as the *mdio* command lists it.
    With a legacy MII driver this is the name of the Ethernet device, for
    example 'ethernet@ff700000'.

phyaddr
    address at which the switch answers on the MDIO bus, in decimal. A switch
    in single-chip addressing mode answers at 0.

port
    device address within the switch, in decimal: a port of the switch, or 27
    (0x1b) for its global registers.

reg
    register number within that device, in decimal

value
    value to write, in hex

A read shows the 16-bit value in hex and nothing else. A write shows nothing.

The command talks to the switch directly, so a write is not reflected in
anything the board has configured.

Example
-------

This reads the switch's global status register, register 0 of device 27. The
top bits report the PPU, the switch's own PHY polling unit, as active, which
is what mv88e_sw_reset() waits to see clear::

    => mvsw_reg read ethernet@ff700000 0 27 0
    0xc800

This sets the global control register to reset the switch and leave the PPU
enabled::

    => mvsw_reg write ethernet@ff700000 0 27 4 c400

Where the bus name is wrong, the command cannot reach the switch::

    => mvsw_reg read mdio 0 27 0
    No such device: mdio
    sw_wait_rdy: Error reading command register

Configuration
-------------

The command is only available if CONFIG_MV88E6352_SWITCH=y.

Return value
------------

The return value $? is set to 0 (true) if the register is read or written. If
the MDIO bus cannot be found or the switch's SMI interface stays busy, the
return value $? is set to 1 (false).

See also
--------

* :doc:`b53_reg<b53_reg>` for the same job on a Broadcom switch, whose
  registers are reached by page rather than by device address
* :doc:`ethsw<ethsw>` for switches which U-Boot drives through a switch
  command rather than by register
* :doc:`mii<mii>` for the ordinary PHY registers on the same MDIO bus
