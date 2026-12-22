.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: iopset (command)

iopset command
==============

Synopsis
--------

::

    iopset <port> <pin> <cmd> <value>

Description
-----------

The iopset command sets one bit of one I/O port register of an MPC8xx SoC.
It is the companion of :doc:`iopinfo<iopinfo>`, which shows the same
registers a port at a time.

port
    the port, A to D. Lower case is accepted as well

pin
    the pin, in decimal, counted from the most significant end of the port's
    register: 0 to 15 for ports A, C and D, whose registers are 16 bits wide,
    and 0 to 31 for port B, whose registers are 32 bits wide. A number up to
    31 is accepted for any port, so a pin the port does not have writes a
    reserved bit

cmd
    which register to change:

    dat
        the data register, so the level driven on an output pin

    dir
        the direction register: 1 makes the pin an output, 0 an input

    par
        the pin assignment register: 1 gives the pin to the on-chip
        controller which owns it, 0 makes it general-purpose

    odr
        the open drain register: 1 makes the pin drive low only, 0 makes it
        drive both ways

    sor
        the special options register of port C: 0 selects the first option
        for the pin and 1 the second

    int
        the interrupt edge of a port C pin: 1 selects the falling edge, 0
        either edge

value
    0 or 1

Only the first letter of *cmd* is looked at, except that 'd' needs a second
letter to tell *dat* from *dir*, and only the first character of *value* is
looked at.

Note the pin numbering is that of iopset and of the iopin_t helpers it uses,
which is not quite the column heading iopinfo prints: the two agree for port
B and the heading is sixteen more than the pin number for ports A, C and D.

The command is not repeatable, so pressing Enter at the prompt does not set
the bit a second time.

Example
-------

The output below is derived from the code rather than captured, since no
MPC8xx board can be run in a test environment.

Drive pin 5 of port A high. Neither command prints anything of its own::

    => iopset A 5 dir 1
    => iopset A 5 dat 1

Hand pin 8 of port C back to the controller which owns it::

    => iopset c 8 par 1

An unrecognised *cmd* is reported::

    => iopset A 5 foo 1
    iopset: unknown command foo

A port beyond D, a pin above 31 or a value which is neither 0 nor 1 is
refused without a message, and only the return value says so::

    => iopset E 5 dat 1
    => echo $?
    1

Too few arguments show the usage message::

    => iopset A 5 dat
    iopset - set I/O Port registers

    Usage:
    iopset PORT PIN CMD VALUE
    PORT: A-D, PIN: 0-31, CMD: [dat|dir|par|odr|sor|int], VALUE: 0|1

Configuration
-------------

The command is only available if CONFIG_CMD_IMMAP=y, which needs
CONFIG_MPC8xx=y: the registers belong to that SoC family and the file is
arch/powerpc/cpu/mpc8xx/immap.c.

Return value
------------

The return value $? is 0 (true) if the bit is set. It is 1 (false) if the
port, the pin, the command word or the value cannot be understood, and the
register is then left alone. Too few or too many arguments show the usage
message and $? is 1 (false) as well.

See also
--------

* :doc:`iopinfo<iopinfo>` for reading the registers this command writes
* :doc:`gpio<../gpio>` for the same pins through driver model, which keeps
  track of which pin belongs to what
* :doc:`siuinfo<siuinfo>` for the System Interface Unit registers
* :doc:`memcinfo<memcinfo>` for the memory controller registers
* :doc:`carinfo<carinfo>` for the clocks and reset registers
* :doc:`brginfo<brginfo>` for the baud rate generators
* :doc:`mw<../mw>` for writing a whole register at once
