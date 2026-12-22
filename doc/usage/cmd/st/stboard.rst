.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stboard (command)

stboard command
===============

Synopsis
--------

::

    stboard
    stboard [-y] <Board> <VarCPN> <Revision> <VarFG> <BOM>

Description
-----------

The stboard command reads and writes the board reference which
STMicroelectronics programs into one word of the SoC's
one-time-programmable area. With no argument it shows the reference; with
five it writes one, which can be done only once per board.

ST codifies a product in three parts, all of which are printed on the board
itself:

Commercial Product Name (CPN)
    the type of board, such as STM32MP157C-EV1, which carries a board
    identifier of the form MBxxxx

Finished Good (FG)
    what the board is fitted with apart from the SoC, such as an LCD or
    Wi-Fi, written as a string like EVA32MP157A1$AU1

BOM
    the cost variant of one Finished Good, which distinguishes two boards
    differing only in who supplied a component

The OTP word packs the identifier and the three indices into 32 bits:

======= ====== =============================================
Bits    Base   Field
======= ====== =============================================
31:16   hex    board identifier, MBxxxx
15:12   dec    CPN variant, 1 to 15
11:8    dec    board revision, as an index with A = 1
7:4     dec    Finished Good variant, 0 to 15
3:0     dec    BOM, 1 to 15
======= ====== =============================================

which the command shows as::

    Board: MB<Board> Var<VarCPN>.<VarFG> Rev.<Revision>-<BOM>

The word is read through the BSEC driver, so the command needs that driver
and is built for the ST boards alone. Its number depends on the SoC: 59 on
an STM32MP15x, 60 on an STM32MP13x and 246 on an STM32MP21x, STM32MP23x or
STM32MP25x. The reading form also reports whether that word carries the
permanent lock, which stops it being written again.

The writing form refuses to touch a word which already holds a reference,
and refuses a board identifier which is not one of the ten this command
knows: 0x1272, 0x1263, 0x1264, 0x1298, 0x1341, 0x1497, 0x1605, 0x1635,
0x1936 and 0x2059. It asks for confirmation before programming, unless *-y*
is given, and sets the permanent lock once the word is written. All of this
is irreversible: the word cannot be written a second time and the lock
cannot be lifted.

The revision is a single letter from A to O, the fifteen values the four-bit
field can hold.

Example
-------

The output below comes from an STM32MP157C-EV1, which carries board MB1263.
Showing the reference of a board which has one::

    => stboard
    Board: MB1263 Var1.1 Rev.B-01
          OTP 59 NOT locked !

A board whose word has never been written::

    => stboard
    Board : OTP board FREE
          OTP 59 NOT locked !

Writing the reference of a revision B board, variant 1.1, BOM 1::

    => stboard 1263 1 B 1 1
    Board: MB1263 Var1.1 Rev.B-01
    => OTP[59] = 12631211
    Warning: Programming BOARD in OTP is irreversible!
    Really perform this OTP programming? <y/N>
    y
    BOARD programming done

The same word read back afterwards shows the lock::

    => stboard
    Board: MB1263 Var1.1 Rev.B-01
          OTP 59  locked !

An attempt to write a board whose word is already programmed::

    => stboard 1264 1 B 1 1
    Board: MB1263 Var1.1 Rev.B-01
    ERROR: OTP board not FREE

An identifier which is not an ST board is reported after the reference it
would have written::

    => stboard 9999 1 B 1 1
    Board: MB9999 Var1.1 Rev.B-01
    => OTP[59] = 99991211
    Unknown board MB9999

A field outside its range names the argument which is wrong and the usage
message follows it::

    => stboard 1263 1 B 1 99
    argument 5 invalid: 99
    stboard - read/write board reference in OTP

    Usage:
    stboard
      Print current board information
    stboard [-y] <Board> <VarCPN> <Revision> <VarFG> <BOM>
      Write board information
      - Board: xxxx, example 1264 for MB1264
      - VarCPN: 1...15
      - Revision: A...O
      - VarFG: 0...15
      - BOM: 1...15

Configuration
-------------

The command is enabled by CONFIG_CMD_STBOARD, which is default y on the ST
STM32MP13x, STM32MP15x, STM32MP21x, STM32MP23x and STM32MP25x boards and
depends on CONFIG_ARCH_STM32MP. It needs the BSEC driver, which the same
boards enable.

Return value
------------

The variable *$?* takes the following values

+---+---------------------------------------------------------------+
| 0 | the reference is shown, or the word is programmed             |
+---+---------------------------------------------------------------+
| 1 | the BSEC device is missing, the OTP word or its lock cannot   |
|   | be read, the word already holds a reference, the identifier   |
|   | is not an ST board, the confirmation is declined, or the      |
|   | write fails                                                   |
+---+---------------------------------------------------------------+
| 1 | the usage message is shown, for a wrong number of arguments   |
|   | or a field outside its range                                  |
+---+---------------------------------------------------------------+

See also
--------

* :doc:`stm32key<../stm32mp/stm32key>` for the keys in the same OTP area,
  which are programmed and locked the same way
* :doc:`stm32prog<../stm32mp/stm32prog>` for the update session, whose virtual
  OTP partition lets a host read and write these words
* :doc:`fuse<../fuse>` for reading and writing an OTP word by number,
  without the names and the locking this command applies
* :doc:`../../../board/st/stm32mp1` for the boards this reference identifies
