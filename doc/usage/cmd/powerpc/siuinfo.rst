.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: siuinfo (command)

siuinfo command
===============

Synopsis
--------

::

    siuinfo

Description
-----------

The siuinfo command shows the System Interface Unit (SIU) registers of an
MPC8xx SoC. The SIU holds the bus and reset configuration, the hardware and
software watchdogs and the interrupt controller, so these registers say how
the chip talks to the rest of the board.

Each value is read straight from the internal memory map at
CONFIG_SYS_IMMR, in big-endian order, and shown as eight hex digits:

SIUMCR
    SIU module configuration: the bus arbitration mode, the parity and
    debug-pin configuration and the pin multiplexing

SYPCR
    system protection control: the software watchdog count, its prescaler
    and enable, and the bus monitor timing. cpu_init_f() writes it from
    CONFIG_SYS_SYPCR where the MPC8xxx watchdog driver is not in use, and
    the driver writes it where it is

SWT
    the software watchdog timer, which counts down and is reloaded by
    servicing the watchdog

SIPEND and SIMASK
    the pending and masked interrupt-request bits of the SIU interrupt
    controller

SIEL
    the edge or level selection for each of those interrupts, and whether
    each may wake the chip

SIVEC
    the vector of the highest-priority interrupt currently pending

TESR
    transfer error status: why the last bus error happened, and whether it
    was on an instruction or a data access

SDCR
    the SDMA configuration, which cpu_init_f() sets to 0x40 on an MPC885
    and 0x01 on the other MPC8xx parts

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is repeatable, so pressing Enter at the prompt shows the
registers again.

Example
-------

The output below is derived from the code and from the configuration of
CMPC885 rather than captured, since no MPC8xx board can be run in a test
environment. SIUMCR, SYPCR and SDCR are the values that board's
configuration leads to; the counter, interrupt and error registers are shown
as a quiet board has them, and on a running board they hold whatever the
watchdog and the interrupt controller have reached::

    => siuinfo
    SIUMCR= 00620000 SYPCR = ffffff87
    SWT   = 00000000
    SIPEND= 00000000 SIMASK= 00000000
    SIEL  = 00000000 SIVEC = 00000000
    TESR  = 00000000 SDCR  = 00000040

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

* :doc:`reginfo<../reginfo>` for the same registers along with the memory
  controller and the system integration timers, in one listing
* :doc:`memcinfo<memcinfo>` for the memory controller registers on their own
* :doc:`carinfo<carinfo>` for the clocks and reset registers
* :doc:`iopinfo<iopinfo>` for the I/O port registers
* :doc:`brginfo<brginfo>` for the baud rate generators
* :doc:`md<../md>` for reading one of these registers by address
