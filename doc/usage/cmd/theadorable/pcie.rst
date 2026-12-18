.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pcie (command, theadorable)

pcie command
============

Synopsis
--------

::

    pcie

Description
-----------

The pcie command checks the two PCIe devices a theadorable Armada XP board
is built with and says whether each of them is there and has trained its
link to the expected speed and width. It takes no argument.

The board has two PCIe ports, which its devicetree enables as port 0 with
one lane and port 2 with four lanes, and the devices on them do not always
come up: the board code looks for the PLX PEX switch at start-up and
power-cycles the board when it cannot find it. The command is the same
check in a form a script can use, so that a board can be left running
overnight and the morning's bootcount says how it went.

Two devices are checked, in this order:

======= =========== ======= =======
Bus     Device       Speed   Width
======= =========== ======= =======
0       1, func 0    1       1
1       1, func 0    2       4
======= =========== ======= =======

*Speed* is the current link speed of the PCIe link-status register, where 1
is 2.5GT/s and 2 is 5GT/s, and *width* is the number of lanes the link has
trained. The command insists on exactly these values, which are what this
board's hardware gives when everything is in order.

For each device which answers, the command prints a line naming it and the
link it has::

    Detected PCIe device: VendorID 0x<vendor> DeviceId 0x<device> @ BDF <bus>.<dev>.<func>
    Established speed=<speed> width=<width>

and stops at the first device which is missing or has the wrong link,
leaving the second device unchecked. A complete run therefore prints two
pairs of lines and returns 0. The identifiers are those of the parts
fitted, so they differ from one build of the board to the next.

Example
-------

The output below is derived from the code rather than captured, since
nothing in the tree can run this board.

The usual failure, where the device on the first port has not appeared::

    => pcie
    Failed to find PCIe device @ BDF 0.1.0

A device which is there but whose link is not what the board expects ends
the run with these two lines, the first giving the link it did train::

    Established speed=1 width=1
    Detected incorrect speed/width!!!

The board code suggests this soak test, which reboots for as long as the
PCIe devices keep coming up correctly and stops at the first run which
fails::

    bootcmd=echo bootcount=$bootcount; pcie ;if test $? -eq 0;
            then echo PCIe status okay, resetting...; reset; else;
            echo PCIe status NOT okay, hanging (bootcount=$bootcount); fi;

Configuration
-------------

The command has no CONFIG of its own. It is built for the theadorable board
whenever CONFIG_PCI is enabled, which configs/theadorable_debug_defconfig
does, and is left out of the xPL builds.

Return value
------------

The variable *$?* takes the following values

+---+------------------------------------------------------+
| 0 | both devices are present with the expected link      |
+---+------------------------------------------------------+
| 1 | a device is missing, or its link speed or width is   |
|   | wrong                                                |
+---+------------------------------------------------------+
| 1 | the usage message is shown, for any argument         |
+---+------------------------------------------------------+

See also
--------

* :doc:`pci<../pci>` for listing the devices on the bus and reading their
  configuration space, which is where this command gets its figures from
* :doc:`bootcount<../bootcount>` for the counter the soak test above reads
* :doc:`test<../test>` for the comparison that script makes on the return
  value
