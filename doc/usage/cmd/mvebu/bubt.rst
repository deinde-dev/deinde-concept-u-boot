.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: bubt (command)

bubt command
============

Synopsis
--------

::

    bubt [file-name [destination [source]]]

Description
-----------

The bubt command burns a new boot image onto the flash a Marvell Armada board
boots from. It reads the image into memory, checks that its header is sound
and that it is meant for the device about to receive it, then erases and
writes it. The name is short for 'burn u-boot'.

The image is the whole boot image for the SoC rather than U-Boot alone: on
Armada 8K and CN913x it is the flash-image.bin that the Trusted Firmware
build produces, which holds the boot ROM header, the firmware and U-Boot.
Burning it replaces what the board boots, so an image which is wrong for the
board leaves it needing recovery over UART.

file-name
    name of the image file to read, which defaults to
    CONFIG_MVEBU_UBOOT_DFLT_NAME, 'flash-image.bin' unless the board sets a
    name of its own

destination
    device to burn the image to: spi, nand, mmc or sata, defaulting to the
    flash the board boots from (see Configuration below)

source
    device to read the image from: tftp, usb, mmc or sata, defaulting to
    tftp

The arguments are positional, so the source cannot be chosen without naming
the destination, nor the destination without naming the file.

The image is read to the address in $loadaddr, or to CONFIG_SYS_LOAD_ADDR
where that variable is not set. A tftp source takes the server and the
board's own address from the environment, exactly as
:doc:`tftpboot<../tftpboot>` does; a usb, mmc or sata source reads the file
from device 0 of that interface, through any filesystem U-Boot can read.

Where the image lands depends on the destination, since each boot ROM looks
for it in its own place:

spi
    offset 0 of the flash on CONFIG_SF_DEFAULT_BUS and CONFIG_SF_DEFAULT_CS,
    with as many whole erase blocks erased as the image occupies

nand
    offset 0 of the current NAND device, with the image rounded up to the
    erase block size

mmc
    LBA 1 of an SD card, the boot ROM reading from there and leaving LBA 0
    for the partition table, or LBA 0 of the boot partition an eMMC device is
    configured to boot from. An eMMC which boots from the user area takes the
    image at LBA 4096 instead. The device is the one
    CONFIG_ENV_MMC_DEVICE_INDEX names, and the command puts the hardware
    partition back as it found it

sata
    sector 1 of the first SCSI disk on a 32-bit Armada. The Armada 3700 boot
    ROM reads a partition rather than a fixed sector, so there the command
    looks for the MBR partition of type 'M' or the GPT partition whose type
    GUID is 6828311A-BA55-42A4-BCDE-A89BB5EDECAE

What the command can check about the image before writing it depends on the
SoC:

Armada 8K and CN913x
    the header magic, the checksum over the header and the checksum over the
    image which follows it

Armada 3700
    the version of the TIM header, which must be 3.5 or 3.6, and the SHA-1,
    SHA-256 or SHA-512 hash it holds for each image within it. A trusted
    image is accepted without its hashes being checked

32-bit Armada (370, XP, 375, 38x, 39x)
    the checksum of the version-1 header and the checksum of the data block
    the header points at

Armada 3700 and 32-bit Armada also check that the boot device named in the
header is the destination given, so that an image built for SPI is not burnt
to NAND. On Armada 3700 and Armada 38x the fuses are read as well: a signed
image is refused where secure boot is not fused on, an unsigned one where it
is, and the boot device the fuses name must be the one the image is for.

Example
-------

This burns a new boot image onto the SPI flash of an Armada 8040 DB, reading
it from a TFTP server whose address is already in the environment. The
command needs a Marvell board, so the output is derived from the code rather
than captured, and the lines of the transfer itself are left out, being the
ones :doc:`tftpboot<../tftpboot>` shows::

    => bubt
    Burning U-Boot image "flash-image.bin" from "tftp" to "spi"
    Bytes transferred = 1241088 (12f000 hex)
    Image checksum...OK!
    Erasing 1245184 bytes (19 blocks) at offset 0 ...Done!
    Writing 1241088 bytes from 0x800000 to offset 0 ...Done!

The image is 0x12f000 bytes, which is not a whole number of the flash's 64KB
erase blocks, so 19 blocks are erased to hold it. It is written at the
board's CONFIG_SYS_LOAD_ADDR of 0x800000, mvebu_db_armada8k setting no
loadaddr of its own.

A destination which is not one of the four devices is reported before
anything is read::

    => bubt flash-image.bin flash
    Error: Unknown destination "flash"

Configuration
-------------

The command is only available if CONFIG_CMD_MVEBU_BUBT=y, which is the
default on CONFIG_ARCH_MVEBU. The choice of CONFIG_MVEBU_SPI_BOOT,
CONFIG_MVEBU_NAND_BOOT, CONFIG_MVEBU_MMC_BOOT or CONFIG_MVEBU_SATA_BOOT sets
the default destination, and CONFIG_MVEBU_UBOOT_DFLT_NAME the default file
name.

A device can only be used where the build has what it needs: spi wants
CONFIG_SPI_FLASH, nand CONFIG_CMD_NAND, mmc CONFIG_DM_MMC with
CONFIG_MMC_WRITE, sata CONFIG_SCSI, usb CONFIG_USB_STORAGE and tftp
CONFIG_CMD_NET. Naming one which is missing reports it as inactive and
nothing is read or written.

Return value
------------

The return value $? is 0 (true) if the image is burnt.

It is 1 (false) if the destination or the source is not one of the devices
above, if either is inactive, if the file cannot be read, if the image fails
its checks, or if the write fails. Each of those reports what went wrong
first.

The usage message is shown if more than three arguments are given.

See also
--------

* :doc:`tftpboot<../tftpboot>` for fetching a file over TFTP, which is how
  this command reads an image by default
* :doc:`sf<../sf>` for erasing and writing SPI flash by hand, which is what
  this command does for a spi destination
* :doc:`nand<../nand>` for the same on raw NAND
* :doc:`mmc<../mmc>` for choosing the hardware partition an eMMC device boots
  from, which decides where this command writes
* :doc:`mvebu_comphy_rx_training<mvebu_comphy_rx_training>` for the other
  command these boards carry, which tunes a SerDes lane
