.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: msr (command)

msr command
===========

Synopsis
--------

::

    msr read <op>
    msr write <op> <hi> <lo>

Description
-----------

The msr command reads and writes machine-status registers (MSRs) on x86 CPUs.
The information is a 64-bit value split into two parts, <hi> for the top 32
bits and <lo> for the bottom 32 bits. All three values are in hex.

The operation <op> selects what information is read or written.

Only the boot CPU is reached. There is no check that the CPU implements the
register asked for, so reading or writing one it does not know about can raise
a general-protection fault, which U-Boot reports as an exception.

msr read
~~~~~~~~

This reads an MSR and displays the value obtained.

msr write
~~~~~~~~~

This writes a value to an MSR.

Configuration
-------------

The msr command is only available on x86.

Example
-------

This shows reading msr 0x194 which is MSR_FLEX_RATIO on Intel CPUs::

    => msr read 194
    00000000 00011200   # Bits 16 (flex ratio enable) and 20 (lock) are set

This shows adjusting the energy-performance bias on an Intel CPU::

    => msr read 1b0
    00000000 00000006     # 6 means 'normal'

    => msr write 1b0 0 f  # change to power-save
    => msr read 1b0
    00000000 0000000f

Return value
------------

The return value $? is 0 (true) if the register is read or written. An unknown
sub-command, or one with too few arguments, shows the usage message instead.

See also
--------

* :doc:`cpuid<cpuid>` for the CPU's own identification, which says which
  registers it implements
* :doc:`mtrr<mtrr>` for the memory type range registers, which are MSRs 0x200
  upwards and are easier to read with that command
* :doc:`pmc<../pmc>` for the power settings held by the Intel power-management
  controller rather than by the CPU
