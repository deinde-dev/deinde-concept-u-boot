.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: brginfo (command)

brginfo command
===============

Synopsis
--------

::

    brginfo

Description
-----------

The brginfo command shows the four baud rate generators of the Communication
Processor Module of an MPC8xx SoC. Each generator divides a clock down and
feeds one or more of the serial controllers, so these are the registers which
set the rate of an SMC or SCC port.

The command decodes each of the four BRGC registers onto one line, read
straight from the internal memory map at CONFIG_SYS_IMMR:

RESET
    shown where the generator is held in reset, blank otherwise

ENABLED or DISABLED
    whether the generator counts at all

EXTC
    which clock it divides: 0 for the internal BRGCLK, 1 for the CLK2 pin
    and 2 for the CLK6 pin

ATB
    shown where the generator is in autobaud mode, blank otherwise

DIVIDER
    the register's clock divider field. The generator divides by one more
    than this

bps
    the resulting output frequency, shown only for the internal clock and a
    non-zero divider, since those are the only values the command can work
    out

DIV16
    shown where the extra divide-by-sixteen stage is in circuit, blank
    otherwise

Every field is padded to a fixed width, so the lines stay in columns and a
line ends in blanks where the frequency or DIV16 is not shown.

Two things about the frequency are worth knowing. It is the generator's
output clock, and an SMC or SCC in asynchronous mode samples each bit sixteen
times, so the line rate of a serial port is a sixteenth of the figure shown.
It is also worked out from the core clock, taking no account of the
divide-by-four, -sixteen or -sixty-four which the SCCR[DFBRG] field can put
in front of the generators, so it is only right where that field is zero,
which it is on the boards in the tree.

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is repeatable, so pressing Enter at the prompt shows the
generators again.

Example
-------

The output below is derived from the code and from the configuration of
CMPC885 rather than captured, since no MPC8xx board can be run in a test
environment. That board runs its console on SMC1 at 115200 baud, which the
serial driver sets up on BRG1 with a divider field of 71 from a 132 MHz core
clock; the other three generators are left as they come out of reset::

    => brginfo
    BRG1:        ENABLED EXTC=0     DIVIDER=  71=1833333 bps
    BRG2:       DISABLED EXTC=0     DIVIDER=   0
    BRG3:       DISABLED EXTC=0     DIVIDER=   0
    BRG4:       DISABLED EXTC=0     DIVIDER=   0

Dividing that by the sixteen the asynchronous mode samples at gives 114583
baud, which is as near 115200 as a divider field of 71 reaches.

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

* :doc:`carinfo<carinfo>` for SCCR, whose DFBRG field divides the clock these
  generators run from
* :doc:`siuinfo<siuinfo>` for the System Interface Unit registers
* :doc:`memcinfo<memcinfo>` for the memory controller registers
* :doc:`iopinfo<iopinfo>` for the I/O port registers, which say whether a pin
  is wired to a serial controller
* :doc:`md<../md>` for reading one of these registers by address
