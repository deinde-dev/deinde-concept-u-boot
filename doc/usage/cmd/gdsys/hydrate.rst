.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hydrate (command)

hydrate command
===============

Synopsis
--------

::

    hydrate

Description
-----------

The hydrate command runs a reflection test against the hydra FPGA of a
Guntermann & Drunck ControlCenter DC board, which hangs off the SoC's second
PCIe port. It checks that the link between the two is carrying data correctly,
and it is meant to be left running: each round is one write and one read back,
and the command only stops when Ctrl-C is pressed.

The FPGA inverts whatever is written to its reflection register, so each round
writes 0xdededede and expects 0x21212121 back, then writes 0x21212121 and
expects 0xdededede. A value which does not match is reported with the round it
happened in, and the test carries on.

Each round also reads the PCIe controller's error registers. A non-zero first
error pointer is reported, and an uncorrectable error status is reported and
then cleared, so each error is shown once rather than on every round after it.

A progress line is printed every 10000 rounds, which is the only output of a
test that is going well.

The FPGA is the one found during board initialisation, by its PCI vendor and
device ID; the command does not look for it again. Nothing which this command
writes outlives it, so it is safe to stop at any point.

The command takes no arguments.

Example
-------

This leaves the board testing the link, with a line every 10000 rounds::

    => hydrate
    round 10000
    round 20000
    round 30000
    =>

A round whose read back does not match is reported as it happens, giving what
was read and what was expected::

    => hydrate
    round 1337: read dededede, expected 21212121
    round 10000

The command needs an FPGA which was found at boot::

    => hydrate
    No FPGA found

The example output is derived from the code, since no Guntermann & Drunck
board is available to capture it from.

Configuration
-------------

The command is available on a ControlCenter DC board, which is the only board
building board/gdsys/a38x/hydra.c, and not in an xPL build. There is no
Kconfig option of its own.

Return value
------------

The return value $? is 0 (true) when the test is stopped with Ctrl-C, whether
or not any round reported a mismatch. It is 1 (false) when no hydra FPGA was
found at boot, which the command reports as *No FPGA found*.

See also
--------

* :doc:`ioloop<ioloop>` for the equivalent packet test on a Gazerbeam board
* :doc:`ioreflect<ioreflect>` for the far end of that test
* :doc:`pci<../pci>` for listing the PCI devices, which is where the FPGA is
  found
