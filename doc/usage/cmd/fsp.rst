.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsp (command)

fsp command
===========

Synopsis
--------

::

    fsp hdr

Description
-----------

The fsp command shows information about the Intel Firmware Support Package
(FSP) which U-Boot uses on some x86 boards. The FSP is a binary blob, supplied
by Intel for a particular SoC, which sets up DRAM and the rest of the chipset;
without it U-Boot cannot bring the board up, so the blob is packed into
u-boot.rom and called early in the boot.

Only one sub-command is provided.

fsp hdr
~~~~~~~

Show the FSP information header, which is the table of contents the blob
starts with: where it was built to run, how big it is, which revision it is and
the offset of each function U-Boot may call. The command reads it out of the
blob in place, so the addresses shown are the ones U-Boot used.

The lines are:

FSP
    Address of the blob, and of the information header within it. On FSP 1.x
    the blob is in memory-mapped SPI flash at CONFIG_FSP_ADDR; on FSP 2.x the
    address is that of FSP-S, which is the only component U-Boot keeps a
    pointer to, FSP-M having finished its work in SPL.

Header
    Signature, which is always *FSPH*, with the length and revision of the
    header itself. The revision decides which of the fields below exist.

Image
    Revision of the blob, its eight-character image id, which names the
    silicon it is built for, and the address and size of the blob itself. A
    revision-1 header gives the revision as two numbers and a later one as
    four.

GFX
    Whether the blob can initialise the graphics controller. Shown only for a
    revision-1 header or later.

VPD
    Address and size of the Vital Product Data region, the block of settings
    inside the blob which U-Boot overrides to configure the FSP.

Number of APIs Supported
    How many functions the blob provides, followed by the address of each one
    U-Boot knows about and which this blob has. Shown only up to header
    revision 2; a later header does not carry the count.

Example
-------

This shows the header of the Bay Trail FSP on an Intel Minnowboard MAX, where
the blob is at the default address of 0xfffc0000 in the 8MB ROM. The
revisions, the image id, the sizes and the function addresses all come out of
the blob, so they differ between boards and between FSP releases::

    => fsp hdr
    FSP    : binary fffc0000, header fffc0094
    Header : sign FSPH, size 50, rev 1
    Image  : rev 1.1, id VLYVIEW1, addr fffc0000, size 38000
    GFX    : supported
    VPD    : addr fffc0120, size 20

    Number of APIs Supported : 3
    	TempRamInit : fffc0234
    	FspInit     : fffc0250
    	FspNotify   : fffc026c
    =>

A function whose offset in the header is zero is left out, so this blob
provides the three functions of the original API and none of those added with
FSP 1.1.

Configuration
-------------

The command is only available if CONFIG_HAVE_FSP=y, which the support for each
SoC that needs an FSP selects: Queens Bay, Bay Trail, Braswell, Apollo Lake
and Alder Lake. CONFIG_FSP_VERSION1 or CONFIG_FSP_VERSION2 then picks the
specification the blob follows, and the command reads the header differently
for each.

Return value
------------

The return value $? is 0 (true) if the header is shown.

The usage message is shown if no sub-command is given, or if it is not *hdr*,
or if anything follows it.

See also
--------

* :doc:`hob<hob>` for the Hand-Off Block list the FSP leaves behind, which is
  how U-Boot learns what the blob set up
* :doc:`cbsysinfo<cbsysinfo>` for the equivalent on a board where coreboot,
  rather than U-Boot and the FSP, brings the hardware up
