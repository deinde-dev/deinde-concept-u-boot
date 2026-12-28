.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fru (command)

fru command
===========

Synopsis
--------

::

    fru capture <addr> <size>
    fru display
    fru board_gen <addr> <manufacturer> <board-name> <serial-no> <part-no> <revision>

Description
-----------

The fru command reads a Field Replaceable Unit (FRU) information table, as
defined by the IPMI Platform Management FRU Information Storage Definition,
out of memory and shows what it says about the board: who made it, what it
is called, its serial and part numbers and its revision. AMD and Xilinx
boards keep such a table in an I2C EEPROM, so the table normally reaches
memory either from the board code, which reads the EEPROM while the board
is being identified, or from an :doc:`eeprom<../eeprom>` read done by hand.

Only version 1.0 of the format is handled, and only the common header, the
board-information area and an OEM MultiRecord holding MAC addresses are
understood. The internal-use, chassis-information and product-information
areas are reported as present and otherwise skipped.

The table is parsed into a single static structure, so *display* shows
whatever *capture* read last. Where the board code has already identified
the board from its FRU EEPROM, that data is in place before the first
command runs and *display* works on its own.

fru capture
~~~~~~~~~~~

This parses the table at <addr> and keeps what it finds. The checksum of
the common header is checked, as is the checksum of each MultiRecord
header, and every area offset and length is checked against <size> so that
a truncated or corrupt table is rejected rather than read past its end.

Nothing is printed when the table is parsed. The board-information area
must hold at least five fields, which is what the format requires.

The MAC addresses in a MultiRecord of the Xilinx OEM type are kept as well.
A problem in that record is not an error, since the board information has
been captured by then: the record is skipped and the command still
succeeds.

addr
    address of the FRU table, in hex

size
    length of the buffer holding the table, in hex. This is the size of the
    buffer read from the device, not the size of the table, which the
    command works out from the header.

After a capture, 'fru_addr' holds the address of the board-information
area, which is not the address the table starts at.

fru display
~~~~~~~~~~~

This shows the table captured earlier, as the offsets named in the common
header followed by each field of the board-information area. An empty
field is left out.

fru board_gen
~~~~~~~~~~~~~

This writes a table at <addr> with a board-information area built from the
rest of the arguments, which is a way of making a table to program into a
blank EEPROM. The File ID field is set to 'U-Boot generator'. The
checksums are worked out and the area is padded to a multiple of eight
bytes, as the format requires.

'fru_addr' is set to <addr> and 'filesize' to the length of the table, so
the result can be written out with the usual commands without working out
how long it is.

Note that none of the arguments is optional: a field which is not known has
to be given as an empty string.

manufacturer
    board manufacturer

board-name
    product name of the board

serial-no
    board serial number

part-no
    board part number

revision
    board revision, which is a field of the Xilinx extension rather than of
    the format itself

Example
-------

A table can be built in memory with no hardware involved, which shows what
each of the three sub-commands does::

    => fru board_gen 1000000 AMD KV260 12345 ABC-123 1.0
    => printenv fru_addr filesize
    fru_addr=1000000
    filesize=40
    => fru capture 1000000 40
    => fru display
    *****COMMON HEADER*****
    Version:1
    *** No Internal Area ***
    *** No Chassis Info Area ***
    Board Area Offset:8
    *** No Product Info Area ***
    *** No MultiRecord Area ***
    *****BOARD INFO*****
    Version:1
    Board Area Length:56
    Time in Minutes from 0:00hrs 1/1/96: 0
     Manufacturer Name: AMD
     Product Name: KV260
     Serial No: 12345
     Part Number: ABC-123
     File ID: U-Boot generator
     Revision Number: 1.0

Asking for the table before one has been captured reports that there is
nothing to show::

    => fru display
    FRU data not available please run fru parse
    Command 'display' failed: Error -22

Configuration
-------------

The command is only available if CONFIG_CMD_FRU=y, which is offered to AMD
and Xilinx boards alone, since the code sits in their common board
directory. CONFIG_FRU_SC=y takes the MAC addresses from the record the
system controller uses rather than the one the main CPU uses.

Return value
------------

The return value $? is 0 (true) if the sub-command did its work and 1
(false) if the table cannot be parsed or if nothing has been captured. In
both of those cases the sub-command which failed is named along with the
error number behind it.

A sub-command given too few arguments shows the usage message instead, as
does *capture* when an address or a size is not a valid hex number.

See also
--------

* :doc:`eeprom<../eeprom>` for reading the table off the chip which holds it,
  and for writing a generated one back
* :doc:`tlv_eeprom<../tlv_eeprom>` for the same sort of board information in
  the ONIE TlvInfo format, which other boards use
