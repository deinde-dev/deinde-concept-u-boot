.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: smn (command)

smn command
===========

Synopsis
--------

::

    smn md <addr> [<count> [<bus>]]
    smn mw <addr> <value> [<bus>]

Description
-----------

The smn command reads and writes registers on the System Management Network
(SMN) of an AMD EPYC Turin processor. Most of the processor's internal
blocks, such as the IOHC, NBIF, data fabric and SMU, have their registers
only in this space, which is reached through an index/data pair in the
configuration space of a root complex.

md
    Read <count> 32-bit words (default 1) starting at <addr>, both in hex.

mw
    Write a 32-bit word to <addr>.

bus
    The root bus whose index/data pair to use, in hex. The default is 0. The
    same space is reached through any root bus. A bus can only be given after
    a count.

Configuration
-------------

The smn command is available on AMD EPYC Turin, where CONFIG_ARCH_AMD_TURIN
builds it along with the rest of the SoC's code.

Example
-------

Reading the I/O APIC base register of the root complex for bus 0, which U-Boot
enables at 0xfebf0000::

    => smn md 13d102f0
    13d102f0: febf0001

Reading the data fabric's ECAM-window registers, which U-Boot points at
CONFIG_PCIE_ECAM_BASE with the enable bit set in the low word of the base,
the high word being zero and the limit covering 256 buses::

    => smn md 49000c10 4
    49000c10: b0000001 00000000 bff00000 00000000

Return value
------------

The return value $? is 0 (true) once the words are shown or the word is
written. Neither the read nor the write is checked, so an address which no
block answers reads as 0xffffffff or 0 rather than failing.

It is 1 (false), with the usage message, if no sub-command or no address is
given, if the sub-command is neither md nor mw, if mw is given no value, if
more than four arguments are given, or if an argument starts with a '-',
since the command takes no options.

See also
--------

* :doc:`fch<fch>` for the southbridge of the same processor, whose interrupt
  routing is reached through I/O ports rather than through SMN
* :doc:`mca<mca>` for the machine-check banks of the same processor
* :doc:`pci<../pci>` for the configuration space which holds the index/data
  pair this command drives
* :doc:`md<../md>` and :doc:`mw<../mw>` for reading and writing memory, which
  these sub-commands are named after
