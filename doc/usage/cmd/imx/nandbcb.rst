.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: nandbcb (command)

nandbcb command
===============

Synopsis
--------

::

    nandbcb init <addr> <off|partition> <len>
    nandbcb bcbonly <off|partition> <fw1-off> <fw1-size> [<fw2-off> <fw2-size>]
    nandbcb dump <off|partition>

Description
-----------

The nandbcb command writes and reads the Boot Control Blocks which the boot
ROM of an i.MX or Vybrid part looks for at the start of raw NAND. The ROM
cannot read a filesystem, nor even a plain image at a fixed offset: it reads a
Firmware Configuration Block (FCB) from one of the first few pages, and the
FCB says where the boot image begins, how the NAND is wired up and which ECC
layout to use. A Discovered Bad Block Table (DBBT) usually follows it.

This is the same job as kobs-ng does from Linux, and the layouts it writes are
compatible.

The FCB is written several times over, in case one of the pages holding it
goes bad: the ROM searches for the first good copy. By default the command
writes four copies, one per erase block, and the DBBT four more after them,
with the boot image after that. The rest of the partition is then split in
two, for a primary and a secondary image, so that a failed update can fall
back on the previous one.

nandbcb init
~~~~~~~~~~~~

This writes the whole lot: it erases the partition, writes *len* bytes of the
image found at *addr* in memory as both the primary and the secondary image,
skipping bad blocks, and then writes the FCB and DBBT copies describing them.
This is the sub-command to use after loading an SPL or a combined image into
memory. The same bytes go to both images, so an update leaves no older
version to fall back on.

nandbcb bcbonly
~~~~~~~~~~~~~~~

This writes only the FCB and the DBBT, describing an image which is already
in the NAND, so that the two can be updated separately. The offset and size
of the primary image are given in hex, and a second pair may be given for the
secondary image. Note that the command does **not** erase the blocks it is
about to write, so ``mtd erase`` has to be run over the BCB area first; the
help text says as much.

nandbcb dump
~~~~~~~~~~~~

This reads the structures back and prints every field of the FCB and the
DBBT, followed by the offset and size of the two images the FCB names. It
also reads the further copies and compares them with the first, reporting any
which differ — which is how a partly written or partly worn-out search area
shows itself.

addr
    memory address of the image to write, in hex

off|partition
    where the boot control blocks live: either a hex offset into the current
    NAND device, or the name of an MTD partition. A partition name gives the
    command the size of the area as well, which is what it divides between
    the two images.

len
    number of bytes of the image to write, in hex

fw1-off, fw2-off
    offset of the primary and secondary images in the NAND, in hex

fw1-size, fw2-size
    size of those images in bytes, in hex, rounded up to a page

The command works on the current NAND device, the one ``nand device`` selects,
and says so if none has been chosen.

Example
-------

The output is derived from the code rather than captured, since no i.MX board
with raw NAND is in reach of the test lab.

This writes a new SPL as the boot image of an i.MX6UL board::

    => nand device 0
    Device 0: nand0, sector size 128 KiB
    => mtdparts add nand0 0x400000@0 spl
    => fatload mmc 0:1 0x80800000 SPL
    69632 bytes read in 9 ms (7.4 MiB/s)
    => nandbcb init 0x80800000 spl 0x11000
    Erasing at 0x3e0000 -- 100% complete.
    Write firmware0 @0x100000 offset, 0x11000 bytes written: OK
    Write firmware1 @0x280000 offset, 0x11000 bytes written: OK
    NAND FCB write to 0x400 offset 0x0 written: OK
    NAND FCB write to 0x400 offset 0x20000 written: OK
    NAND FCB write to 0x400 offset 0x40000 written: OK
    NAND FCB write to 0x400 offset 0x60000 written: OK
    NAND DBBT write to 0x80000 offset 0x800 written: OK
    NAND DBBT write to 0xa0000 offset 0x800 written: OK
    NAND DBBT write to 0xc0000 offset 0x800 written: OK
    NAND DBBT write to 0xe0000 offset 0x800 written: OK

Note the first two values of each 'NAND FCB write' line read the wrong way
round: the first is the size written and the second the offset, so the four
lines are four copies of a 1024-byte block at 0, 0x20000, 0x40000 and
0x60000. The DBBT lines give offset first and then size, which for a 2KB-page
device is a page.

This reads them back. The FCB has some sixty fields and only the first few
are shown here::

    => nandbcb dump spl
    FCB
      checksum = 0x00000000
      fingerprint = 0x20424346
      version = 0x01000000
      datasetup = 80
      datahold = 60
      addr_setup = 25
      ...
      fw1_start = 512
      fw2_start = 1280
      fw1_pages = 34
      fw2_pages = 34
      dbbt_start = 256
      ...
    DBBT :
      checksum = 0x00000000
      fingerprint = 0x54424244
      version = 0x01000000
      dbbtpages = 0
    Firmware: image #0 @ 0x200 size 0x11000
    Firmware: image #1 @ 0x500 size 0x11000

The 'Firmware:' lines mix units: the address is a page number, as the FCB
holds it, while the size is in bytes.

Configuration
-------------

The command is available if CONFIG_CMD_NANDBCB=y, which needs
CONFIG_MTD_RAW_NAND and CONFIG_CMD_MTDPARTS, and is the default on i.MX6,
i.MX7 and i.MX8M boards with the MXS NAND controller.

The layout differs from part to part and the command chooses it from the SoC
at run-time, so the same command writes a different structure on each. i.MX6,
i.MX6UL, i.MX6SX, i.MX7, i.MX8MQ, i.MX8MM, i.MX8MN, i.MX8MP, i.MX8QM, i.MX8QXP
and Vybrid VF610 are recognised and anything else is refused. Vybrid is the
odd one out: it writes a single FCB with Hamming encoding and no DBBT at all.
On i.MX8MN, i.MX8MP, i.MX8QXP and i.MX8QM the number of FCB copies and the
offset of the secondary image come from fuses rather than from the default,
and the command reports the count it read.

Return value
------------

The return value $? is 0 (true) when the structures have been written or
read. It is 1 (false) when the SoC is not one of those listed, when no NAND
device has been selected, when the partition or offset cannot be resolved,
when the images do not fit in the area given, or when a read or write of the
flash fails.

The usage message is shown, which also gives 1, when fewer than two arguments
are given, or when a sub-command is given the wrong number of arguments — four
for *init*, two for *dump*, and at least four for *bcbonly*. A sub-command
name which is none of the three shows the usage message as well.

See also
--------

* :doc:`nand<../nand>` for reading, writing and erasing the same device, which
  this command's structures sit at the start of
* :doc:`mtdparts<../mtdparts>` for naming the partition this command takes its
  area from
* :doc:`mtd<../mtd>` for erasing the boot control blocks before *nandbcb
  bcbonly* rewrites them
* :doc:`nboot<../nboot>` for booting an image which the boot ROM found this way
