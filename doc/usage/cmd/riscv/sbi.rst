.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: sbi (command)

sbi command
===========

Synopsis
--------

::

    sbi

Description
-----------

The sbi command displays information about the SBI (Supervisor Binary
Interface) implementation which U-Boot is running on. On RISC-V that is the
firmware U-Boot was started by, such as OpenSBI; on sandbox it is the
emulated implementation provided by CONFIG_SANDBOX_SBI.

The command takes no arguments and no options.

Example
-------

On a RISC-V board started by OpenSBI the output may look like:

::

    => sbi
    SBI 1.0
    OpenSBI 1.3
    Machine:
      Vendor ID 0
      Architecture ID 0
      Implementation ID 0
    Extensions:
      Set Timer
      Console Putchar
      Console Getchar
      Clear IPI
      Send IPI
      Remote FENCE.I
      Remote SFENCE.VMA
      Remote SFENCE.VMA with ASID
      System Shutdown
      SBI Base Functionality
      Timer Extension
      IPI Extension
      RFENCE Extension
      Hart State Management Extension
      System Reset Extension
      Performance Monitoring Unit Extension
      Debug Console Extension

The first line gives the version of the RISC-V SBI specification which the
implementation conforms to. The second line names the implementation and its
version, or reports the implementation ID where it is not one the command
knows. The Machine section shows the values of the machine information
registers, each line being left out where the implementation does not answer
that call. The Extensions section lists the implemented SBI extensions.

Sandbox answers the base extension alone, since there is no machine below it
to set a timer, send an interrupt or reset, and it reports an implementation
ID outside the range the specification assigns:

::

    => sbi
    SBI 2.0
    Unknown implementation ID 0x5342
    Machine:
      Vendor ID 0
      Architecture ID 0
      Implementation ID 0
    Extensions:
      SBI Base Functionality

Return value
------------

The return value $? is 0 (true) when the implementation conforms to SBI 0.2
or later. It is 1 (false) when the specification version cannot be read,
which an implementation older than SBI 0.2 cannot answer; the command then
reports::

    No SBI 0.2+

Configuration
-------------

To use the sbi command you must specify CONFIG_CMD_SBI=y.

See also
--------

* :doc:`cpu<../cpu>` for the CPUs themselves rather than the interface below
  U-Boot
* :doc:`bdinfo<../bdinfo>` for the rest of the board information
* :doc:`reset<../reset>` for restarting the board, which on RISC-V goes
  through the system reset extension listed here
* :doc:`mpxy<../mpxy>` for the channels of the message proxy extension, where
  that is one of the extensions listed here
