.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cpld (command)

cpld command
============

Synopsis
--------

::

    cpld reset
    cpld reset altbank
    cpld reset nand
    cpld reset sd
    cpld dump

Description
-----------

The cpld command resets an NXP QorIQ or Layerscape reference board through
the CPLD sitting next to the SoC, which also selects the flash bank the SoC
reads its Reset Configuration Word (RCW) and its firmware from. That makes
it the way to boot the board from the second copy of the firmware, or from
another device, without moving a switch.

Each board carries its own copy of the command, so the sub-commands differ
from one to the next:

.. list-table::
   :header-rows: 1

   * - Board
     - Sub-commands
   * - LS1043ARDB
     - reset, reset altbank, reset nand, reset sd
   * - LS1046ARDB
     - reset, reset altbank, reset sd
   * - T1024RDB
     - reset, reset altbank, dump
   * - T2080RDB
     - reset, reset altbank
   * - T4240RDB
     - reset, reset altbank

reset
    select the default flash bank and reset the board. A bank name which the
    board does not recognise is ignored, so it has the same effect

reset altbank
    select the alternate flash bank, which holds the second copy of the
    firmware, and reset the board

reset nand
    point the RCW source at NAND flash and reset the board. The CPLD version
    decides whether the 2K-page or the 4K-page setting is used

reset sd
    point the RCW source at the SD card and reset the board

dump
    show the CPLD registers by name, each as a hexadecimal byte: the CPLD and
    board versions, the multiplexing and RCW-source registers, the bank
    selection and the clock, UART and LED settings the board has. The board
    is left running

The boards whose table above has no dump sub-command do have the code for it,
but it is compiled only when the board file is built with DEBUG defined.

On T4240RDB the alternate bank is understood only when the board is running
from bank 0 or bank 4. From any other bank the command reports *CPLD Altbank
Fail: Invalid value!* and leaves the board running.

Example
-------

This resets the board into the alternate bank. The command produces no
output of its own, so the next thing on the console is the firmware in that
bank starting up::

    => cpld reset altbank

This selects the default bank again, from the firmware which has just
started::

    => cpld reset

An unrecognised sub-command leaves the board running and shows the usage
message, here on LS1043ARDB::

    => cpld foo
    cpld - Reset the board or alternate bank

    Usage:
    cpld reset: reset to default bank
    cpld reset altbank: reset to alternate bank
    cpld reset nand: reset to boot from NAND flash
    cpld reset sd: reset to boot from SD card

Configuration
-------------

The command has no CONFIG of its own. It is built for each board which has
the CPLD, from that board's directory, and only in the main U-Boot build:
the xPL builds leave it out.

Return value
------------

A sub-command which resets the board does not return, so there is no return
value to check. Where the usage message is shown instead — the command on its
own, or an unrecognised sub-command — the return value $? is set to 1
(false). The dump sub-command sets it to 0 (true).

See also
--------

* :doc:`cpld_cmd<nxp/cpld_cmd>` for the same job on P2041RDB, whose CPLD also
  multiplexes the SerDes lanes
* :doc:`reset<reset>` for resetting the SoC without choosing a flash bank
* *qixis_reset* for the same idea on a board whose sequencer is a QIXIS FPGA
  rather than a CPLD
* :doc:`bmode<bmode>` for choosing where the boot ROM of an i.MX part looks
  for its image, and resetting into that choice
