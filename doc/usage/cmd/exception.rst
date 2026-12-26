.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: exception (command)

exception command
=================

Synopsis
--------

::

    exception <type>

Description
-----------

The exception command is used to test the handling of exceptions like undefined
instructions, segmentation faults or alignment faults.

type
  type of exception to be generated. The available types are architecture
  dependent. Use 'help exception' to determine which are available.

  **ARM (32-bit):**

  breakpoint
    prefetch abort, raised by a BKPT instruction

  unaligned
    data abort, raised by an LDRD whose address is not four-byte aligned

  undefined
    undefined instruction

  **ARM (64-bit):**

  breakpoint
    breakpoint instruction exception, raised by a BRK instruction

  unaligned
    data abort, raised by an LDAR whose address is not naturally aligned.
    Only a core without FEAT_LSE2 faults, so on a v8.4 or later core the
    command reports that the check is unsupported and fails

  undefined
    undefined instruction exception

  **RISC-V:**

  compressed
    compressed instruction, raising an illegal instruction exception where
    the C extension is absent

  ebreak
    breakpoint exception

  ialign16
    16-bit aligned instruction, raising an instruction address misaligned
    exception where the C extension is absent

  rdcycle
    read of the cycle CSR, raising an illegal instruction exception where
    that CSR is not readable in the current privilege level

  unaligned
    load address misaligned, raised by a word load from an address with its
    low two bits set

  undefined
    illegal instruction

  **Sandbox:**

  sigsegv
    illegal memory access, raised by a write through a null pointer

  undefined
    undefined instruction

  **x86:**

  undefined
    undefined instruction

Four of the RISC-V types raise no exception where the system supports the
feature they ask for. Each reports that instead and returns success, so the
command doubles as a way of finding out what the hardware can do:
*compressed*, *ialign16* and *unaligned* say that the system supports the
instruction, and *rdcycle* shows the cycle count it has read.

Example
-------

This is a sandbox build with CONFIG_SANDBOX_CRASH_RESET enabled, started
with the -S flag so that the signal is caught and reported:

::

    => exception undefined

    Illegal instruction
    pc = 0x56076dd1a0f9, pc_reloc = 0x540f9

    resetting ...

Without those two the process exits with the signal instead, and the
addresses differ from one build and one run to the next.

An exception the architecture does not offer is refused before anything
happens:

::

    => exception bogus
    exception - Forces an exception to occur

    Usage:
    exception <ex>
      The following exceptions are available:
      undefined  - undefined instruction
      sigsegv    - illegal memory access

Return value
------------

Where the exception is raised the command does not return, so there is no
return value to check.

The return value $? is 0 (true) for the four RISC-V types which report what
the system supports instead of faulting. It is 1 (false) where the command
cannot do what it is asked: an unknown type, no type at all or more than
one, each of which shows the usage message as well, and the 64-bit ARM
*unaligned* type on a core which cannot be made to fault.

See also
--------

* :doc:`panic<panic>` for stopping U-Boot with a message of your own
* :doc:`reset<reset>` for restarting the board without reporting a problem
* :doc:`backtrace<backtrace>` for the call stack at a point of your own
  choosing, without causing a fault
* :doc:`irqinfo<irqinfo>` for the interrupt handlers which are installed
* :doc:`interrupts<interrupts>` for enabling and disabling interrupts
* :doc:`kgdb<kgdb>` for handing the board to a debugger, which then sees any
  exception this command raises
* :doc:`stackprot_test<stackprot_test>` for damaging the stack instead, which
  the compiler's own check catches
