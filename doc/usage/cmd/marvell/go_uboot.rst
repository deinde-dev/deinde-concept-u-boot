.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: go_uboot (command)

go_uboot command
================

Synopsis
--------

::

    go_uboot <addr>

Description
-----------

The go_uboot command starts a second U-Boot which is already in memory, on a
Marvell OcteonTX2 board. It exists because U-Boot is entered there with the
address of the devicetree in register x1, put there by the firmware: a plain
:doc:`go<../go>` passes no such register, so the second U-Boot would come up
with no devicetree at all. The command is a development aid — the usual way
to test a new build without writing it to the boot flash first.

The command flushes the first MiB of the cache from *addr*, turns the data
cache off, and jumps to *addr* with x0 set to 0 and x1 set to the devicetree
address. That is the address board_fdt_blob_setup() reports, which is the
one the firmware passed to the running U-Boot rather than anything the
environment says, so the second U-Boot sees the same devicetree as the
first.

Nothing is loaded, relocated, decompressed or checked, and the image must be
a U-Boot built for this board: anything else takes the board down. Load it
somewhere other than the address this U-Boot is running at, which is
CONFIG_PPL_TEXT_BASE.

addr
    address of the second U-Boot's entry point, hexadecimal

Example
-------

This starts a U-Boot which :doc:`tftpboot<../tftpboot>` has already put at
0x20000000::

    => go_uboot 20000000
    ## Starting U-Boot at 0000000020000000 (FDT at 0000000004f00000)...

The banner of the second U-Boot follows that line. The second address is
whatever the firmware passed; both are printed with %p, which pads to the
full 16 digits and shows no 0x prefix.

Configuration
-------------

The command is built on every OcteonTX2 board; it has no CONFIG of its own.

Return value
------------

The command does not return: the second U-Boot takes the board over. The
return value $? is 1 (false) only when no address is given, in which case the
command shows its usage message and jumps nowhere.

See also
--------

* :doc:`go<../go>` for calling code at an address as a function, which passes
  no devicetree and leaves the caches alone
* :doc:`bootelf<../bootelf>` for starting an ELF file, which finds the entry
  point in the file rather than being told it
* :doc:`booti<../booti>` for booting a Linux kernel, which is given its
  devicetree in the same register
