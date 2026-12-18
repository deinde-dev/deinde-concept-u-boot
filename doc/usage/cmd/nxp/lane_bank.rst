.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: lane_bank (command)

lane_bank command
=================

Synopsis
--------

::

    lane_bank show
    lane_bank sata
    lane_bank sgmii1b
    lane_bank sgmii1c
    lane_bank sgmii2
    lane_bank pciex1
    lane_bank pciex2

Description
-----------

The lane_bank command reassigns the SerDes lanes of the NXP LS1021A-TWR.
Three of the four lanes are wired to more than one on-board device, through
a multiplexer the CPLD drives, so SATA, the two SGMII Ethernet interfaces
and PCIe share them and only some combinations can be had at once.

show
    print the current assignment of lanes B, C and D, and which of lanes B
    and C carries SGMII 1. This is the only form which changes nothing

The remaining forms write the CPLD's serdes_mux register, set its
soft_mux_on register so that register overrides the physical switches, and
then reset the board, which is what makes the SoC's SerDes block come up in
the new arrangement:

sata
    lane B to SATA

sgmii1b
    lane B to SGMII 1. SGMII 1 can only be on one lane, so this takes lane C
    off it, leaving lane C on PCIe

sgmii1c
    lane C to SGMII 1, which likewise takes lane B off SGMII 1 and leaves it
    on SATA

sgmii2
    lane D to SGMII 2

pciex1
    lane C to a one-lane PCIe port

pciex2
    lanes C and D to a two-lane PCIe port

Lane A is not multiplexed and the command says nothing about it.

Changing the assignment is a way to stop a device working, so the help text
carries a warning and this page repeats it: do not use these forms without
knowing what the board expects.

Example
-------

Reading the current assignment::

    => lane_bank show
    Serdes Lane B: SATA,
    Serdes Lane C: SGMII 1,
    Serdes Lane D: PCIe,
    SGMII 1 is on lane C.

Moving lane D to the second Ethernet interface. The board resets, so the
console goes on with the firmware starting up again::

    => lane_bank sgmii2
    Set serdes lane D to SGMII 2.
    Reset board to enable configuration

An argument which is not one of the seven draws the usage message::

    => lane_bank sgmii3
    lane_bank - Multiplexed function setting for SerDes Lanes

    Usage:
    lane_bank sata
            -change lane B to sata
    lane_bank sgmii1b
    ...

Configuration
-------------

The command is part of the board code rather than of a command Kconfig
symbol of its own. It is present unless the build boots from QSPI
(CONFIG_QSPI_BOOT or CONFIG_SD_BOOT_QSPI).

Return value
------------

The return value $? is 0 (true) after ``lane_bank show``, and 1 (false) for
a missing argument or one the command does not recognise. A form which
changes the assignment does not return, since the board resets.

See also
--------

* :doc:`cpld_reset` for the reset this command uses, and for putting the
  CPLD's registers back so the physical switches choose the lanes again
* :doc:`boot_bank` for the other thing the same CPLD selects, the flash bank
  the SoC boots from
* :doc:`cpld_cmd` for the P2041RDB, whose CPLD multiplexes four SerDes lanes
  through a sub-command of one command
* :doc:`lx2160_serdes` for inspecting the SerDes of an LX2160A, which is
  configured by the Reset Configuration Word rather than by a CPLD
