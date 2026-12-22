.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: memcinfo (command)

memcinfo command
================

Synopsis
--------

::

    memcinfo

Description
-----------

The memcinfo command shows the memory controller registers of an MPC8xx SoC.
The memory controller drives the external bus, so these registers say which
chip select covers which address range, how wide each device is and how its
cycles are timed.

Each value is read straight from the internal memory map at CONFIG_SYS_IMMR,
in big-endian order:

BR0 to BR7 and OR0 to OR7
    the base and option register of each of the eight banks. The base
    register gives the bank's start address, its port size, whether it is
    valid and which machine runs its cycles; the option register gives the
    address mask, so the size of the bank, along with the wait states and
    the burst behaviour. cpu_init_f() writes these from the board's
    CONFIG_SYS_BRn_PRELIM and CONFIG_SYS_ORn_PRELIM settings

MAR
    the memory address register, used to run a UPM pattern against a
    particular address

MCR
    the memory command register, which runs a UPM pattern or writes one of
    the UPM's RAM words

MAMR and MBMR
    the machine A and machine B mode registers, which hold the refresh
    timer, the loop count and the address multiplexing for the two user
    programmable machines

MSTAT
    the memory status: the write-protection and parity error bits

MPTPR
    the periodic timer prescaler, which divides the bus clock down to the
    refresh rate the UPMs run at

MDR
    the memory data register, holding the word last read from or written to
    the UPM RAM

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is repeatable, so pressing Enter at the prompt shows the
registers again.

The 16-bit registers are shown as four hex digits and the 32-bit ones as
eight, so each value ends in the same column.

Example
-------

The output below is derived from the code and from the configuration of
CMPC885 rather than captured, since no MPC8xx board can be run in a test
environment. The eight pairs of base and option registers are the values
that board's configuration leads to; the rest are shown as they are after
reset, since that board drives no UPM::

    => memcinfo
    BR0   = 40000801 OR0   = ffc00924
    BR1   = 00000081 OR1   = fc000e00
    BR2   = c0000401 OR2   = ffff8142
    BR3   = e0000801 OR3   = ff00010a
    BR4   = d0000801 OR4   = fc000d08
    BR5   = c8000801 OR5   = ffff8d10
    BR6   = 80000801 OR6   = ffff8908
    BR7   = f0000001 OR7   = ffff810a
    MAR   = 00000000 MCR   = 00000000
    MAMR  = 00000000 MBMR  = 00000000
    MSTAT =     0000
    MPTPR =     0400 MDR   = 00000000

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

* :doc:`reginfo<../reginfo>` for these registers along with the System
  Interface Unit and the system integration timers, in one listing
* :doc:`siuinfo<siuinfo>` for the System Interface Unit registers on their own
* :doc:`carinfo<carinfo>` for the clocks and reset registers
* :doc:`iopinfo<iopinfo>` for the I/O port registers
* :doc:`brginfo<brginfo>` for the baud rate generators
* :doc:`md<../md>` for reading one of these registers by address
