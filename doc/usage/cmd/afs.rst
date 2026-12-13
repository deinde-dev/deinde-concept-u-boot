.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: afs (command)

afs command
===========

Synopsis
--------

::

    afs
    afs exists <image>
    afs load <image>
    afs load <image> <address>

Description
-----------

The afs command reads images held in parallel NOR flash in the layout which
the ARM Firmware Suite defines, as the ARM Ltd reference designs (Versatile,
RealView and Versatile Express) use it. Each image ends with a footer in the
last bytes of a flash sector, giving the image's name, where in the flash it
starts and ends, and one or more regions, each with its own offset in the
flash, its size and the address it is meant to be loaded at.

With no arguments the command lists every image it finds. The first call
scans the sectors of every flash bank for a footer, in either the version-1
or the version-2 format, and remembers up to 32 images; later calls use what
that scan found, so an image written after the first call is not seen.

image
    name the footer gives the image, which is matched in full

address
    address to load the image to, overriding the one in its footer,
    hexadecimal

The exists sub-command reports whether an image of that name is in the
flash, without loading it. The load sub-command copies each of the image's
regions out of the flash, either to the address given on the command line or
to the one its footer asks for, and sets the **filesize** environment
variable to the total number of bytes copied.

A version-2 footer carries a checksum over its image info. If that does not
come out right the command says so and goes on anyway, since the rest of the
footer is usually still readable.

Example
-------

This example is from sandbox, whose emulated CFI chip holds its contents in
memory which U-Boot allocates at start-up, so the flash addresses differ
from one build to the next. The image itself is the one
``test/cmd/armflash.c`` writes into the first sector; on a board the
addresses are those the NOR flash itself answers to.

::

    => afs
    Image: "sandbox-image" (v2):
        Entry point: 0x01000000
        Attributes: 0x00000001: ARM executable
        Flash mem start: 0x17210000
        Flash mem end: 0x17210000
        region 0
            load address: 01000000
            size: 00000020
            offset: 00000000

The image is then loaded, first to the address its footer asks for and then
to one given on the command line:

::

    => afs load sandbox-image
    loaded region 0 from 17210000 to 01000000, 00000020 bytes
    => afs load sandbox-image 72d9cb0
    loaded region 0 from 17210000 to 072D9CB0, 00000020 bytes

Configuration
-------------

The afs command is available if CONFIG_CMD_ARMFLASH=y, which needs the CFI
flash driver, CONFIG_FLASH_CFI_DRIVER=y.

Return value
------------

The return value $? is 0 (true) if the images are listed, if the named image
exists or if it is loaded. It is 1 (false) if the image is not in the flash,
if it has no load address and none was given, or if the command is not
understood.

See also
--------

* :doc:`flinfo<flinfo>` for the banks and sectors this command scans
* :doc:`erase<erase>` for erasing a sector before a new image is written
  to it
* :doc:`protect<protect>` for keeping a sector holding an image from being
  erased
* :doc:`go<go>` for starting an image once it has been loaded
* :doc:`bootelf<bootelf>` for starting one which is an ELF file
