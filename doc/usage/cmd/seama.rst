.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: seama (command)

seama command
=============

Synopsis
--------

::

    seama <dst_addr> [index]

Description
-----------

The seama command is used to load and decode SEAttle iMAges from NAND
flash to memory.

This type of flash image is found in some D-Link routers such as
DIR-645, DIR-842, DIR-859, DIR-860L, DIR-885L, DIR890L and DCH-M225,
as well as in WD and NEC routers on the ath79 (MIPS), Broadcom
BCM53xx, and RAMIPS platforms.

This U-Boot command will read and decode a SEAMA image from raw NAND
flash on any platform. As it is always using big endian format for the
data, decoding is always necessary on platforms such as ARM.

The image is always read from the first raw-NAND chip, whichever chip
the nand command has made current. The whole image, header and all, is
read to the given address and the payload is then decoded over the top
of it, so the payload ends up at the address itself.

dst_addr
    destination address of the byte stream to be loaded

index
    the image index (0, 1, 2..) can be omitted. Only the first image is
    read at present, so a larger index is reported but has no effect

Example
-------

This is on a D-Link router, where the image occupies most of the chip::

    => seama 0x01000000
    Loading SEAMA image 0 from nand0
    SEMA IMAGE:
      metadata size 36
      image size 8781764
      checksum 054859cfb1487b59befda98824e09dd6
    Decoding SEAMA image 0x01000040..0x01860044 to 0x01000000

Configuration
-------------

The command is available if CONFIG_CMD_SEAMA=y.

Return value
------------

Along with the general rules for setting $?, the environment variable
$seama_image_size is set to the size of the payload, which is the image
size from the header, without the header or the metadata.

See also
--------

* :doc:`nand<nand>` for writing an image into the chip in the first place,
  and for reading it back without decoding it
* :doc:`nboot<nboot>` for loading a U-Boot legacy image from raw NAND and
  booting it
* :doc:`mtd<mtd>` for the generic command, which reaches raw NAND as well
  as every other memory technology device
* :doc:`go<go>` for starting the decoded image, which is what a router's
  boot command does once the image is in memory
