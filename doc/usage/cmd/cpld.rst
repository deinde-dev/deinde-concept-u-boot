.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cpld (command)

cpld command
============

Synopsis
--------

On the NXP boards::

    cpld reset
    cpld reset altbank
    cpld reset nand
    cpld reset sd
    cpld dump

On the Renesas boards::

    cpld info
    cpld read addr
    cpld write addr val

Description
-----------

Two unrelated commands share this name. On the NXP reference boards the
command resets the board through its CPLD, choosing the flash bank to boot
from; on the Renesas R-Car boards it reads and writes the CPLD's registers,
and the board is reset by the :doc:`reset<reset>` command instead.

NXP QorIQ and Layerscape boards
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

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

Renesas R-Car boards
~~~~~~~~~~~~~~~~~~~~

The Renesas starter kits and development boards put a CPLD next to the SoC
to hold the mode pins (MD0 onwards) which the SoC samples at reset, the
DIP-switch settings, the multiplexing of the pins the board's connectors
share, and a register which resets the board. The command reads and writes
those registers, so it shows how the board came up and can change what the
next reset does.

Each board has its own CPLD, its own register map and its own way of
reaching it:

.. list-table::
   :header-rows: 1

   * - Board
     - SoC
     - Connection
     - Sub-commands
   * - Stout
     - R-Car H2
     - bit-banged over four GPIOs
     - read, write
   * - ULCB
     - R-Car H3, M3-W, M3-N
     - bit-banged over four GPIOs
     - info, read, write
   * - V3HSK
     - R-Car V3H
     - I2C
     - info, read, write
   * - V3MSK
     - R-Car V3M
     - bit-banged MDIO
     - info, read, write

info
    show the registers which describe the board, one per line and each
    labelled. ULCB shows the CPLD version, the mode setting (MD0..28), the
    multiplexer setting and DIP switch SW6, all in hexadecimal. V3HSK and
    V3MSK show the product code, the CPLD version, the mode setting
    (MD0..26), DIP switches SW4 and SW5 and the power and peripheral
    configuration in hexadecimal, then the PCB and SoC versions as
    *major.minor* and the PCB serial number in decimal. The DIP-switch
    values are inverted on the way out, so a bit reads as 1 when its switch
    is on. Stout has no info sub-command: it prints its version, mode,
    multiplexer, HDMI and DIP-switch registers while the board starts up

read addr
    show the register at hexadecimal address *addr*

write addr val
    write hexadecimal *val* to the register at hexadecimal address *addr*.
    Nothing is printed

Each board accepts the addresses its own CPLD has, and no others:

.. list-table::
   :header-rows: 1

   * - Board
     - Addresses read and write accept
   * - Stout
     - 0x00 mode, 0x01 multiplexer, 0x02 HDMI, 0x08 DIP switch, 0x80 reset,
       0xff version
   * - ULCB
     - 0x00 mode, 0x02 multiplexer, 0x08 DIP switch SW6, 0x80 reset,
       0xff version
   * - V3HSK
     - 0x0000 to 0x0037
   * - V3MSK
     - 0x000 to 0x00e

Any other address draws an error message and the usage message. On V3HSK and
V3MSK the identification registers which info reads — 0x1000 onwards and
0x300 onwards — lie outside that range, so they can be seen only with info.

The reset register can be written like any other, so *cpld write 80 1*
resets a Stout or ULCB board, as does *cpld write 24 1* on V3HSK and
*cpld write a 1* on V3MSK. The :doc:`reset<reset>` command does the same
through the sysreset driver which lives in the same file. A write to a
read-only register is accepted and has no effect.

On Stout a write to the multiplexer register keeps the SCIFA0 console
connected to the on-board USB serial chip whatever the value asks for, so
that the command cannot cut the console off.

Example
-------

These examples are from the NXP boards.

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

The rest are from the Renesas boards.

This reads DIP switch SW4 of a V3HSK board, which is at address 0x0020 and
reads 0xff with none of its switches on::

    => cpld read 20
    0xff

This asks for an address the board does not have, which draws the error and
the usage message::

    => cpld read 100
    cpld invalid addr
    cpld - CPLD access

    Usage:
    cpld info
    cpld read addr
    cpld write addr val

ULCB words that error *Invalid CPLD register address* and Stout, which has
no info sub-command, leaves that line out of its usage message.

Configuration
-------------

The command has no CONFIG of its own. It is built for each board which has
the CPLD, from that board's directory, and only in the main U-Boot build:
the xPL builds leave it out. On V3HSK and V3MSK the file also holds the
board's sysreset driver, so the command arrives with CONFIG_SYSRESET.

Return value
------------

On the NXP boards a sub-command which resets the board does not return, so
there is no return value to check. Where the usage message is shown instead —
the command on its own, or an unrecognised sub-command — the return value $?
is set to 1 (false). The dump sub-command sets it to 0 (true).

On the Renesas boards info, read and write set $? to 0 (true). The usage
message, which the command shows when the sub-command is missing or unknown
or the address is not one the board has, sets it to 1 (false), as does a
failure to find the CPLD device.

See also
--------

* :doc:`cpld_cmd<nxp/cpld_cmd>` for the same job on P2041RDB, whose CPLD also
  multiplexes the SerDes lanes
* :doc:`reset<reset>` for resetting the SoC without choosing a flash bank,
  which on the Renesas boards writes the same CPLD register
* :doc:`qixis_reset<nxp/qixis_reset>` for the same idea on a board whose
  sequencer is a QIXIS FPGA rather than a CPLD
* :doc:`bmode<imx/bmode>` for choosing where the boot ROM of an i.MX part looks
  for its image, and resetting into that choice
