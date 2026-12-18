.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: max6957aax (command)

max6957aax command
==================

Synopsis
--------

::

    max6957aax R|r <reg>
    max6957aax <reg> <val>

Description
-----------

The max6957aax command reads and writes the registers of the MAX6957AAX
port expander of a WORK Microwave work_92105 board. The expander sits on
the SPI bus, driven by hand through spi_xfer() rather than by a driver, and
its port pins carry the signals of the board's HD44780 display module: the
chip select is GPO 15 of the LPC32xx, pin 8 is an input and pins 9 to 19
are outputs.

The first argument decides which way the transfer goes. If it starts with
*r* or *R*, the second argument is the number of a register to read; with
anything else the first argument is itself a register number and the second
is the value to write into it. Both numbers are read with the usual prefix
rules, so a plain number is decimal and 0x makes it hexadecimal.

The registers the board itself uses are:

======= =================================================================
Reg     Contents
======= =================================================================
0x04    configuration; the board writes 0x01 to take the chip out of
        shutdown
0x0a    port configuration for pins 8 to 11; the board writes 0x56, which
        makes pin 8 an input and pins 9, 10 and 11 outputs
0x0b    port configuration for pins 12 to 15, written as 0x55
0x0c    port configuration for pins 16 to 19, written as 0x55
0x28    pin 8, the one input
0x29    pin 9, the display's RS signal
0x2a    pin 10, the display's R/W signal
0x2b    pin 11, the display's enable signal
0x4c    pins 12 to 19 as one byte, the display's data bus
======= =================================================================

A single pin is at 0x20 plus its number and a group of eight at 0x40 plus
the number of the first pin, which is where the last two entries come from.

Both forms take exactly two arguments; any other number shows the usage
message. The command does not check that the register number is one the
chip has, nor that a write form's first argument is a number at all: a word
which does not parse is taken as register 0, the chip's no-operation
register.

The command is a debugging aid for the display, and the board's Kconfig
marks it as deprecated because the expander has no driver-model driver.

Example
-------

The output below is derived from the code rather than captured, since
nothing in the tree can run this board.

Reading the configuration register of a board which has brought the
expander up::

    => max6957aax r 0x04
    MAX6957 reg 0x04 read 0x01

Reading the one input pin::

    => max6957aax r 0x28
    MAX6957 reg 0x28 read 0x00

Raising the display's enable signal, which is pin 11::

    => max6957aax 0x2b 1
    MAX6957 reg 0x2b wrote 0x01

Putting a byte on the display's data bus::

    => max6957aax 0x4c 0x41
    MAX6957 reg 0x4c wrote 0x41

One argument is not enough::

    => max6957aax r
    max6957aax - SPI MAX6957 display write/read

    Usage:
    max6957aax max6957aax - write or read display register:
            max6957aax R|r reg - read display register;
            max6957aax reg val - write display register.

Configuration
-------------

The command is enabled by CONFIG_CMD_MAX6957, which exists only for the
work_92105 board and is set in configs/work_92105_defconfig.

Return value
------------

The variable *$?* takes the following values

+---+-----------------------------------------------+
| 0 | the register is read or written               |
+---+-----------------------------------------------+
| 1 | the usage message is shown, for a wrong       |
|   | number of arguments                           |
+---+-----------------------------------------------+

The command has no way of telling whether the expander answered, so a read
of a chip which is not there reports success and a value of its own.

See also
--------

* :doc:`hd44780<hd44780>` for driving the display module these ports are
  wired to, which writes the same registers a byte at a time
* :doc:`sspi<../sspi>` for sending an arbitrary message to a device on the
  SPI bus, which is what this command does for one chip
* :doc:`gpio<../gpio>` for the pins of a driver-model expander, which is
  how a board written today would reach these ports
