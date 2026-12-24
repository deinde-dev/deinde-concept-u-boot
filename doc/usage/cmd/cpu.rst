.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2024 NXP

.. index::
   single: cpu (command)

cpu command
===========

Synopsis
--------

::

    cpu list
    cpu detail
    cpu release <core ID> <addr>

Description
-----------

The *cpu* command prints information about the CPUs, and releases a CPU core
to a given address to run applications.


cpu list
~~~~~~~~

The 'list' subcommand lists and prints brief information of all the CPU cores,
the CPU information is provided by vendors' CPU driver. The first column is the
sequence number of the core, which is what the 'release' subcommand takes.
Where the driver offers no description, '<no description>' is shown in its
place.

cpu detail
~~~~~~~~~~

The 'detail' subcommand prints more details about the CPU cores, including
CPU ID, core frequency and feature list. A microcode version and a device ID
follow where the driver claims those features. The ID is the platform CPU ID
the driver reports, which is not the sequence number in the first column.
Where the driver offers no detail at all, '(no detail available)' is shown in
place of the extra line.

cpu release
~~~~~~~~~~~

The 'release' subcommand is used to release a CPU core to run a baremetal or
RTOS application.
The parameter <core ID> is the sequence number of the CPU core to release.
The parameter <addr> is the address to run of the specified core after release.


Examples
--------

cpu list
~~~~~~~~

This example lists all the CPU cores on i.MX8M Plus EVK:
::

    u-boot=> cpu list
      0: cpu@0      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C
      1: cpu@1      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 30C
      2: cpu@2      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C
      3: cpu@3      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C

cpu detail
~~~~~~~~~~

This example prints the details of the CPU cores on i.MX8M Plus EVK:
::

    u-boot=> cpu detail
      0: cpu@0      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C
            ID = 0, freq = 1.2 GHz: L1 cache, MMU
      1: cpu@1      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 30C
            ID = 0, freq = 1.2 GHz: L1 cache, MMU
      2: cpu@2      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C
            ID = 0, freq = 1.2 GHz: L1 cache, MMU
      3: cpu@3      NXP i.MX8MP Rev1.1 A53 at 1200 MHz at 31C
            ID = 0, freq = 1.2 GHz: L1 cache, MMU

cpu release
~~~~~~~~~~~

This example shows releasing the last CPU core to run an RTOS application, on
i.MX8M Plus EVK:
::

     u-boot=> load mmc 1:2 c0000000 /hello_world.bin
     66008 bytes read in 5 ms (12.6 MiB/s)
     u-boot=> dcache flush; icache flush
     u-boot=> cpu release 3 c0000000
     Released CPU core (mpidr: 0x3) to address 0xc0000000


Return value
------------

The return value $? is set to 0 (true) if the command succeeds. It is set to 1
(false) if the core 'release' names does not exist, or the CPU driver refuses
to release it; nothing is printed in the first case, so $? is the only sign of
it. It is also set to 1 if no sub-command is given, if the sub-command is not
one the command knows, or if a sub-command is given the wrong number of
arguments, with the usage message shown in each of those cases.

Configuration
-------------

The cpu command is available if CONFIG_CMD_CPU=y.

See also
--------

* :doc:`dhry<dhry>` for measuring what a CPU actually achieves, rather than
  what it claims for itself
* :doc:`cpuid<x86/cpuid>` for the raw CPUID registers on x86
* :doc:`bdinfo<bdinfo>` for the rest of the board information
* :doc:`ufetch<ufetch>` for the core count alongside the other board details
* :doc:`rproc<rproc>` for the remote processors beside the ones U-Boot runs on
* :doc:`sbi<riscv/sbi>` for the interface the firmware below U-Boot provides
  on RISC-V
* :doc:`clocks<clocks>` for the clock rates an i.MX, SoCFPGA, Atheros or
  MPC83xx SoC reports, the Arm core clock among them
