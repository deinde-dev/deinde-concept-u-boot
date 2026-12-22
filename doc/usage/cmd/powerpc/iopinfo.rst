.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: iopinfo (command)

iopinfo command
===============

Synopsis
--------

::

    iopinfo

Description
-----------

The iopinfo command shows the I/O port registers of an MPC8xx SoC in binary,
a bit per pin, so that the configuration of a single pin can be read off
against a column heading.

An MPC8xx has four ports. Port A has 16 pins and port B 18, both on the
Communication Processor Module; ports C and D belong to the System Interface
Unit and have 12 and 13 pins. Each port has a set of registers, not all of
which exist for every port:

DIR
    direction: whether the pin drives or is read

PAR
    pin assignment: whether the pin is general-purpose or is wired to the
    on-chip controller which owns it

ODR
    open drain: whether the pin drives low only, or both ways. Ports A and B
    have this for their first eight pins

SO
    special options, which pick between two functions of a dedicated port C
    pin

DAT
    the value driven on an output pin, or read from an input one

INT
    the interrupt status of a port C pin

The output comes in three blocks. A heading of four lines numbers the columns
from 0 to 31, written downwards as tens and units; then ports A and B, then
the heading again, then ports C and D, then the heading a third time. Within
a block the two ports sit side by side, the left-hand one in the first field
of 32 columns and the right-hand one in the second. Where a port has no such
register, as port D has no SO, the right-hand half of the line is left blank.

Each value is right-aligned in its field, most significant bit first, so the
heading gives the bit number counted in a 32-bit register. Port B's registers
are that wide, so for them the heading is the register's own bit number;
ports A, C and D have 16-bit registers, so for those the heading is sixteen
more than the bit number within the register.

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is repeatable, so pressing Enter at the prompt shows the
ports again.

Example
-------

The layout below is derived from the code rather than captured, since no
MPC8xx board can be run in a test environment. The bits themselves are a
board's own and are shown here as zeros; what the example gives is which
registers appear, how many pins each port has and how the columns line up.
The PC_SO line and the PC_INT line are each padded with blanks on the right,
which are trimmed here::

    => iopinfo
           --------------------------------        --------------------------------
           00000000001111111111222222222233        00000000001111111111222222222233
           01234567890123456789012345678901        01234567890123456789012345678901
           --------------------------------        --------------------------------
    PA_DIR                 0000000000000000 PB_DIR               000000000000000000
    PA_PAR                 0000000000000000 PB_PAR               000000000000000000
    PA_ODR                         00000000 PB_ODR                         00000000
    PA_DAT                 0000000000000000 PB_DAT               000000000000000000
           --------------------------------        --------------------------------
           00000000001111111111222222222233        00000000001111111111222222222233
           01234567890123456789012345678901        01234567890123456789012345678901
           --------------------------------        --------------------------------
    PC_DIR                     000000000000 PD_DIR                    0000000000000
    PC_PAR                     000000000000 PD_PAR                    0000000000000
    PC_SO                      000000000000
    PC_DAT                     000000000000 PD_DAT                    0000000000000
    PC_INT                     000000000000
           --------------------------------        --------------------------------
           00000000001111111111222222222233        00000000001111111111222222222233
           01234567890123456789012345678901        01234567890123456789012345678901
           --------------------------------        --------------------------------

Configuration
-------------

The command is only available if CONFIG_CMD_IMMAP=y, which needs
CONFIG_MPC8xx=y: the registers belong to that SoC family and the file is
arch/powerpc/cpu/mpc8xx/immap.c.

Return value
------------

The return value $? is 0 (true), unless an argument is given, in which case
the command shows its usage message and $? is 1 (false).

See also
--------

* :doc:`iopset<iopset>` for changing one of these bits
* :doc:`siuinfo<siuinfo>` for the System Interface Unit registers
* :doc:`memcinfo<memcinfo>` for the memory controller registers
* :doc:`carinfo<carinfo>` for the clocks and reset registers
* :doc:`brginfo<brginfo>` for the baud rate generators
* :doc:`gpio<../gpio>` for the pins a driver-model GPIO driver owns, which on
  these boards are the same port A to D pins
* :doc:`md<../md>` for reading one of these registers by address
