.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: spi_nitro_images_addr (command)

spi_nitro_images_addr command
=============================

Synopsis
--------

::

    spi_nitro_images_addr <load_addr> <spi_base_addr>

Description
-----------

The spi_nitro_images_addr command reads the header which the Nitro firmware
images of a Northstar 3 board are packed behind and works out where each
image lies in SPI flash. It writes the answers to the environment, where the
rest of the boot flow picks them up; it moves no image itself.

Nitro is the Broadcom NetXtreme controller on such a board, and the two
images are the firmware, as a FIT, and a configuration file for the SoC.
They are stored one after the other behind a 16-byte header of four 32-bit
words: a signature and a length for each. The header has to be read into
memory first, which `sf read` does, and the command is given the address it
was read to and the offset in flash it was read from.

load_addr
    address the header has been loaded to

spi_base_addr
    offset within SPI flash that it was read from, which is where the
    command counts the images from

Both are read as hexadecimal, whether or not they carry an 0x prefix, and
neither may be zero.

The firmware's signature must be 0xff123456 or the command reports the data
as not being a Nitro image and stops. The configuration file's signature,
0xcf54321a, is optional: a header which does not carry it describes a
firmware image alone.

These environment variables are set, each as hexadecimal without an 0x
prefix:

spi_nitro_fw_itb_start_addr
    offset of the firmware image, being spi_base_addr plus the 16 bytes of
    the header

spi_nitro_fw_itb_len
    length of the firmware image, from the header

spi_nitro_fw_ns3_cfg_start_addr
    offset of the configuration file, following the firmware image

spi_nitro_fw_ns3_cfg_len
    length of the configuration file, from the header

nitro_fastboot_secure
    set to 0, since images found this way are loaded without the secure
    world checking them

The first four are set to 0 before the header is parsed, so a header which
carries no configuration file leaves the pair describing it reading zero
rather than whatever a previous run left there.

Clearing nitro_fastboot_secure is what makes this the unsigned path: the
bcm_ns3 environment reads that variable to choose between loading the
firmware through :doc:`chimp_ld_secure<chimp_ld_secure>` and loading what
these variables point at. Either way the controller is checked with
:doc:`chimp_hs<chimp_hs>` afterwards.

Example
-------

The command needs a Northstar 3 board, so the output below is derived from
the code rather than captured.

With the board's QSPI flash already probed, this reads the header of the
images at offset 0x400000 into memory, then asks the command where the
images are::

    => sf read 0x90000000 0x400000 0x18
    device 0 offset 0x400000, size 0x18
    SF: 24 bytes @ 0x400000 Read: OK
    => spi_nitro_images_addr 0x90000000 0x400000
    => printenv spi_nitro_fw_itb_start_addr spi_nitro_fw_itb_len
    spi_nitro_fw_itb_start_addr=400010
    spi_nitro_fw_itb_len=120000

The firmware is 0x120000 bytes long and starts 16 bytes after the header, so
the configuration file behind it starts at 0x520010::

    => printenv spi_nitro_fw_ns3_cfg_start_addr spi_nitro_fw_ns3_cfg_len
    spi_nitro_fw_ns3_cfg_start_addr=520010
    spi_nitro_fw_ns3_cfg_len=1000

Reading the images from the wrong offset, or from flash which has never been
programmed, gives a header with no signature in it::

    => spi_nitro_images_addr 0x90000000 0x500000
    Invalid Nitro bin file

Return value
------------

The return value $? is 0 (true) if the header is understood and the
variables are set.

It is 1 (false) if the firmware signature is missing, or if a variable
cannot be set.

The usage message is shown if the command is not given exactly two
arguments, and also if either of them is zero.

See also
--------

* :doc:`sf<../sf>` for reading the header this command parses, and for reading
  the images it finds
* :doc:`chimp_ld_secure<chimp_ld_secure>` for the signed path, where the
  secure world finds the firmware itself and this command is not used
* :doc:`chimp_hs<chimp_hs>` for checking that the controller has started the
  firmware
