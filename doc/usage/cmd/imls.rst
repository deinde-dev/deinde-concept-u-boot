.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: imls (command)

imls command
============

Synopsis
--------

::

    imls

Description
-----------

The imls command searches the parallel NOR flash for images and prints the
header of each one it finds. It looks at the start of every erase sector of
every bank, since that is where an image written with the erase and cp
commands begins, and reports the ones which hold either a legacy uImage or a
FIT.

For a legacy image the header is checked before anything is printed: a
sector whose header CRC is wrong is passed over in silence, since a sector
which happens to start with the image magic number is not an image. The
header fields are then shown as the iminfo command shows them, followed by a
check of the payload against the data CRC recorded in the header. That line
reads ``Verifying Checksum ... OK`` when the payload is intact and
``Verifying Checksum ... Bad Data CRC`` when it is not.

For a FIT the structure is checked instead, and the description, timestamp
and the details of each image it contains are printed, as the iminfo command
prints them. The hashes are not verified.

The command takes no arguments: the whole of the flash is searched every
time.

Example
-------

This example is from sandbox, whose emulated bank holds its contents in
memory which U-Boot allocates at start-up, so the addresses differ from one
build to the next. An erased bank holds nothing to report:

::

    => imls
    =>

With a legacy image programmed into the first sector, that sector is
reported and the payload checked:

::

    => imls
    Legacy Image at 0651F000:
       Image Name:   imls test image
       Created:      1970-01-01   0:00:00 UTC
       Image Type:   Sandbox Linux Kernel Image (uncompressed)
       Data Size:    64 Bytes = 64 Bytes
       Load Address: 12345678
       Entry Point:  1234567c
       Verifying Checksum ... OK

A FIT in the same place is listed with each of the images it holds:

::

    => imls
    FIT Image at 0651F000:
       FIT description: imls test FIT
       Created:         1970-01-01   0:00:00 UTC
        Image 0 (kernel)
         Description:   imls test kernel
         Created:       1970-01-01   0:00:00 UTC
         Type:          Kernel Image
         Compression:   uncompressed
         Data Start:    0x0651f108
         Data Size:     64 Bytes = 64 Bytes
         Architecture:  Sandbox
         OS:            Linux
         Load Address:  0x12345678
         Entry Point:   0x1234567c

Configuration
-------------

The imls command is available if CONFIG_CMD_IMLS=y, which needs a parallel
NOR flash driver: CONFIG_FLASH_CFI_DRIVER=y for a CFI device, or another
back end under CONFIG_MTD_NOR_FLASH=y.

The help text also mentions NAND, which the command searches when
CONFIG_CMD_IMLS_NAND is set. That symbol has no Kconfig entry, so no board
can select it and only the NOR half of the command is built.

Return value
------------

The return value $? is 0 (true). Searching the flash cannot fail: a bank
with no images in it simply prints nothing, and an image whose payload does
not match its CRC is reported rather than treated as an error. It is 1
(false) if an argument is given, since the command takes none.

See also
--------

* :doc:`iminfo<iminfo>` for printing the same header for an image in memory
* :doc:`flinfo<flinfo>` for the banks and sectors this command searches
* :doc:`cp<cp>` for programming an image into one of those sectors
* :doc:`bootm<bootm>` for booting an image this command finds
* :doc:`imxtract<imxtract>` for pulling a single component out of an image
* :doc:`afs<afs>` for images held in the same banks in the layout the ARM
  Firmware Suite defines
