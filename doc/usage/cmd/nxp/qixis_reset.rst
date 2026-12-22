.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: qixis_reset (command)

qixis_reset command
===================

Synopsis
--------

::

    qixis_reset
    qixis_reset altbank
    qixis_reset nand
    qixis_reset sd
    qixis_reset ifc
    qixis_reset emmc
    qixis_reset sd_qspi
    qixis_reset qspi
    qixis_reset xspi
    qixis_reset watchdog <period>
    qixis_reset dump
    qixis_reset switch

Description
-----------

The qixis_reset command resets an NXP QorIQ or Layerscape development board
through its QIXIS FPGA sequencer, which also chooses where the SoC looks for
its Reset Configuration Word (RCW) and its firmware on the way up. That makes
it the way to boot the board from a different device, or from the second
copy of the firmware, without moving a switch.

With no argument the command selects the default flash bank and resets the
board. With the name of a boot source it points the sequencer at that source
first, so the SoC comes up reading its RCW from there:

altbank
    the alternate flash bank, which holds the second copy of the firmware

nand
    NAND flash

sd
    the SD card

ifc
    the Integrated Flash Controller

emmc
    the on-board eMMC

sd_qspi
    the SD card, with QSPI support

qspi
    QSPI flash

xspi
    XSPI flash

Not every board wires up every source, and the command says *Not
implemented* for one the board does not have; *No Altbank!* is the same
answer for the alternate bank. The board is left running in that case.

The remaining sub-commands do not reset anything:

watchdog <period>
    arm the FPGA watchdog, which resets the board when the period expires.
    The period is one of 2s, 4s, 8s, 16s, 32s, 1min, 2min, 4min or 8min, and
    the command shows how to use it when the period is missing. A period
    which is not in that list is ignored.

dump
    show the QIXIS registers: the id, arch, scver and model of the FPGA
    itself, the reset control and aux registers, the sixteen brdcfg and
    sixteen dutcfg bytes which hold the board and device configuration, the
    SYSCLK and DDRCLK settings, the watchdog period, and the control and
    status registers

switch
    work out the switch settings matching the current configuration. This is
    board-specific and most boards leave it unimplemented

Example
-------

This resets the board into the alternate bank. The command produces no
output of its own, so the next thing on the console is the firmware in that
bank starting up::

    => qixis_reset altbank

A board which has no NAND flash on the sequencer answers::

    => qixis_reset nand
    Not implemented

Most boards cannot work the switch settings out::

    => qixis_reset switch
    Reverse engineering switch is not implemented for this board

The watchdog needs a period::

    => qixis_reset watchdog
    qixis_reset watchdog <watchdog_period>

An unrecognised argument is reported::

    => qixis_reset foo
    Invalid option: foo

Configuration
-------------

The command is only available if CONFIG_FSL_QIXIS=y.

Return value
------------

The return value $? is set to 0 (true) in every case except an unrecognised
argument, where it is set to 1 (false). A sub-command which resets the board
does not return at all.

See also
--------

* :doc:`boot_bank` for choosing the flash bank on the LS1021A-TWR and the
  LS1012A-RDB, which have no QIXIS FPGA
* :doc:`reset<../reset>` for resetting the SoC without choosing a boot source
* :doc:`bmode<../imx/bmode>` for the same idea on an i.MX part, where the boot
  ROM rather than an FPGA picks the device
* :doc:`wdt<../wdt>` for a watchdog in the SoC itself, rather than in the FPGA
