.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: emmcboot (command)

emmcboot command
================

Synopsis
--------

::

    emmcboot [dev]

Description
-----------

The emmcboot command boots the Freebox Nodebox 10G from one of the two boot
images its eMMC holds, falling back to the other one when the first does not
work. It is the boot path the board has used for years, so the images are in
a format of their own rather than a FIT or a legacy U-Boot image: each bank
starts with an MVEBU image tag giving the size, the CRC and the offsets of
the kernel and the device tree within it.

*dev* is the MMC device number, read as decimal, and defaults to 0. The
command switches that device to hardware partition 0, the user data area,
before reading anything.

Which bank is tried first depends on a reboot counter the command keeps in
the eMMC at CONFIG_NBX_MMC_PART_NRBOOT_OFFSET. It is a pair of 16-bit masks,
*nrboot* and *nrsuccess*, each counting by clearing one more of its low
bits, so the number of boot attempts is the number of zero bits in the mask.
The command prints both masks as they are on the eMMC, then the counts it
reads out of them. The board counts as healthy, and bank1 is tried first,
when both masks have that shape and fewer than four attempts have gone
unanswered; it counts as degraded, and bank0 is tried first, when either
mask has bits cleared elsewhere, when all sixteen attempts are used up,
when it records more successes than attempts, or when attempts exceed
successes by four or more. The healthy path writes the
counter back with one more attempt recorded before it tries anything, so a
board which never reaches the point of clearing a bit of *nrsuccess* ends up
on bank0.

Nothing in U-Boot sets *nrsuccess*: the running system does that once it is
satisfied it has booted, which is what makes the fallback work. A counter
which cannot be read or written at all is treated as degraded, so a board
whose eMMC is unreadable still tries bank0 first.

Each attempt reads the bank's image tag, checks its magic, version and
internal offsets, and prints the image name, build date and build user it
finds. A tag naming a rootfs is refused, since the command cannot place one.
The whole image is then read to the address in *image_addr*, its CRC
checked, the device tree copied to the address in *fdt_addr* and the kernel
moved down to *image_addr*. Both variables are part of the board's default
environment; an attempt which finds either of them unset or zero says so
and gives up on that bank.

Finally the command sets *bootargs* to ``console=`` and the value of the
*console* variable, followed by ``bank=bank0`` or ``bank=bank1`` so that the
system can tell which image it came from, and runs
:doc:`booti<../booti>`. Anything which goes wrong before that point abandons
the bank and moves on to the other one.

Example
-------

This is a healthy board booting its newer image. The command hands over to
*booti*, which prints its own messages and starts the kernel, so it never
returns::

    => emmcboot
     - nr.nrboot = ffff
     - nr.nrsuccess = ffff
     - Nrboot: 0 / Nrsuccess: 0
     - Setting Nrboot to 1
    ## Trying bank1 boot...
    bank1: Found valid tag: nodebox10G / 2026-02-11 09:14 / builder
    ## Booting kernel from bank1...
       Image addr: 0x7000000
       FDT addr:   0x6f00000

Here four attempts have gone without a success, so the counter is not
advanced any further and the stable image is tried first::

    => emmcboot
     - nr.nrboot = fff0
     - nr.nrsuccess = ffff
     - Nrboot: 4 / Nrsuccess: 0
     - Nrboot exceeded
    ## Trying bank0 boot...
    bank0: Found valid tag: nodebox10G / 2025-11-03 17:42 / builder
    ## Booting kernel from bank0...
       Image addr: 0x7000000
       FDT addr:   0x6f00000

On a board whose eMMC has never been programmed both banks are empty, so
both tags fail their magic check and the command gives up::

    => emmcboot
     - nr.nrboot = ffff
     - nr.nrsuccess = ffff
     - Nrboot: 0 / Nrsuccess: 0
     - Setting Nrboot to 1
    ## Trying bank1 boot...
    bank1: invalid TAG magic: ffffffff
    ## Trying bank0 boot...
    bank0: invalid TAG magic: ffffffff
    emmcboot: all boot attempts failed

An MMC device which is not there is reported before any of that::

    => emmcboot 3
    No MMC device 3 found

The output above is worked out from the code rather than captured: the
Nodebox 10G is not a board this documentation can be built and run on.

Configuration
-------------

The command is only available if CONFIG_CMD_NBX_EMMCBOOT=y, which needs
CONFIG_MMC_SDHCI_XENON and is set in mvebu_nbx_88f8040_defconfig. The
offsets and sizes it uses are configurable as well:
CONFIG_NBX_MMC_PART_NRBOOT_OFFSET for the reboot counter, and
CONFIG_NBX_MMC_PART_BANK0_OFFSET, CONFIG_NBX_MMC_PART_BANK0_SIZE,
CONFIG_NBX_MMC_PART_BANK1_OFFSET and CONFIG_NBX_MMC_PART_BANK1_SIZE for the
two banks. A size is the most an image in that bank may claim; a tag asking
for more is refused.

Return value
------------

The return value $? is 1 (false) whenever the command returns at all, since
a boot which works never comes back. It returns early when the MMC device
is missing, when the device cannot be initialised and when the switch to
hardware partition 0 fails; otherwise it returns after both banks have been
tried, having said so.

See also
--------

* :doc:`booti<../booti>`, which this command runs once it has an image and a
  device tree in memory
* :doc:`fbxserial<fbxserial>` for the board's serial number and MAC
  address, which live in the same eMMC
* :doc:`mmc<../mmc>` for reading or writing the same eMMC device by hand,
  which is how a bank is programmed in the first place
