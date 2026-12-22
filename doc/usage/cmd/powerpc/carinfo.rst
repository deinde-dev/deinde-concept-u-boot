.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: carinfo (command)

carinfo command
===============

Synopsis
--------

::

    carinfo

Description
-----------

The carinfo command shows the clocks and reset registers of an MPC8xx SoC.
Between them these three registers set every clock the chip derives from its
oscillator and record what caused the last reset.

Each value is read straight from the internal memory map at CONFIG_SYS_IMMR,
in big-endian order, and shown as eight hex digits:

SCCR
    the system clock control register: the divider for the baud rate
    generators, the bus division factor, the general system clock and
    whether the timebase and the real-time clock run from the oscillator or
    from the PLL output. cpu_init_f() writes the bits CONFIG_SYS_SCCR_MASK
    leaves it free to write, from CONFIG_SYS_SCCR

PLPRCR
    the PLL, low power and reset control register: the multiplication factor
    the PLL applies to the oscillator, so the core clock, together with the
    low-power mode bits. cpu_init_f() writes it from CONFIG_SYS_PLPRCR,
    keeping the multiplier the chip came up with where that setting does not
    name one

RSR
    the reset status register, whose sticky bits say what reset the chip
    last: an external hard or soft reset, a loss of PLL lock, the software
    watchdog, a check stop, the debug port or JTAG. Writing a one back
    clears a bit, which this command does not do

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is repeatable, so pressing Enter at the prompt shows the
registers again.

Example
-------

The output below is derived from the code and from the configuration of
CMPC885 rather than captured, since no MPC8xx board can be run in a test
environment. SCCR and PLPRCR are the values that board's configuration leads
to. RSR depends on what reset the board last, which cannot be derived; it is
shown here as the external hard reset a board reports after power-on::

    => carinfo
    SCCR  = 00420000
    PLPRCR= 374d4000
    RSR   = 80000000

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

* :doc:`siuinfo<siuinfo>` for the System Interface Unit registers
* :doc:`memcinfo<memcinfo>` for the memory controller registers
* :doc:`iopinfo<iopinfo>` for the I/O port registers
* :doc:`brginfo<brginfo>` for the baud rate generators, whose input clock
  SCCR divides
* :doc:`reginfo<../reginfo>` for the System Interface Unit, the memory
  controller and the system integration timers in one listing
* :doc:`bdinfo<../bdinfo>` for the clock rates U-Boot works out from these
  registers, rather than the registers themselves
* :doc:`md<../md>` for reading one of these registers by address
