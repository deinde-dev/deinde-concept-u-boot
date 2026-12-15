.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: addrmap (command)

addrmap command
===============

Synopsis
--------

::

    addrmap

Description
-----------

The addrmap command is used to display non-identity virtual-physical memory
mappings for 32-bit CPUs.

The first column indicates the virtual address.
The second column indicates the physical address.
The third column indicates the mapped size.

Only the entries which have a size are shown, so a board which sets up no
mapping shows the heading on its own.

The command takes no arguments and shows its usage message if it is given one.

Example
-------

The output may look like:

::

    => addrmap
               vaddr            paddr             size
    ================ ================ ================
            e0000000        fe0000000         00100000
            00000000         00000000         04000000
            04000000         04000000         04000000
            80000000        c00000000         10000000
            90000000        c10000000         10000000
            a0000000        fe1000000         00010000

Sandbox maps all of its memory at a virtual address of zero, so there it shows
a single line.

Configuration
-------------

To use the addrmap command you must specify CONFIG_CMD_ADDRMAP=y.
It is automatically turned on when CONFIG_ADDR_MAP is set.

Return value
------------

The return value $? is always 0 (true), unless an argument is given, in which
case it is 1 (false).

See also
--------

* :doc:`bdinfo<bdinfo>` for the addresses of the board's memory and devices
* :doc:`meminfo<meminfo>` for the memory layout and the pages which are mapped
* :doc:`md<md>` for displaying the memory at a virtual address
* :doc:`reginfo<reginfo>` for the PowerPC TLB entries these mappings come from,
  including the invalid ones
