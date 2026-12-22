.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stm32prog (command)

stm32prog command
=================

Synopsis
--------

::

    stm32prog <link> <dev> [<addr>] [<size>]

Description
-----------

The stm32prog command turns the board into a programming target for the
STM32CubeProgrammer tool running on a host. The host sends a FlashLayout
file describing the partitions to write, then the images for each of them;
U-Boot writes each image to the medium the layout names, using the DFU
framework to do the transfers.

It is the command the STM32MP boot ROM's recovery mode ends up in: the ROM
loads TF-A and U-Boot over UART or USB into memory, and U-Boot then runs
this command to update the on-board devices. See
:doc:`../../../board/st/stm32mp1` for the boot pins which select that mode on
each board.

link
    the link the host talks over, either *serial* or *usb*. Only the links
    built in are accepted, so *serial* needs CONFIG_CMD_STM32PROG_SERIAL and
    *usb* needs CONFIG_CMD_STM32PROG_USB.

dev
    instance of that link: the index of the serial device, or the index of
    the USB gadget controller.

addr
    address of a FlashLayout file already in memory. Without it
    CONFIG_SYS_LOAD_ADDR is used, which is where the ROM leaves the file in
    recovery mode. An address of 0 is refused.

size
    size of that file in bytes. It may be left out when the file carries an
    STM32 image header, since the header gives the length.

With no layout at the address, or with one which does not parse, the
command still starts: it offers a single *FlashLayout* DFU alt setting and
waits for the host to send the file. Once the file arrives it is parsed, the
partitions are created, and the host enumerates a second time to see one alt
setting per partition.

Writing a full update to an MMC device makes the GPT partition table as
well, from the names and sizes the layout gives. A partition the layout
marks *D* is erased before anything is written to it, which the command
reports with an *Erasing* line of its own.

The FlashLayout file is a tab-separated table with one line per partition
and six columns:

Opt
    *P* to select the partition, *E* to leave it empty, *D* to delete it, or
    *-* for none of those. *P* must be present.

Id
    the phase number the host uses to address this partition, from 1 to
    0xF0

Name
    the partition name, which is also its GPT name

Type
    *Binary*, *Binary(n)*, *FIP*, *FWU_MDATA*, *ENV*, *System*, *ESP*,
    *FileSystem* or *RawImage*

IP
    the target medium: *none*, *mmc<n>*, *nor<n>*, *nand<n>*, *spi-nand<n>*
    or *ram*

Offset
    the offset in that medium, or the partition name on an eMMC boot
    partition (*boot1*, *boot2*)

Lines beginning with *#* are comments.

When the host has finished it asks for a reset, and the command resets the
board. Where the layout instead loads a kernel into RAM, the command boots
it with :doc:`bootm<../bootm>`, or with :doc:`bootz<../bootz>` for a zImage;
where it loads a U-Boot script, the command runs it with
:doc:`source<../source>`.

Example
-------

This shows an update of the eMMC over USB on an STM32MP157C-EV1, with the
FlashLayout file sent by the host rather than already in memory. The first
*DFU alt info setting* line is the enumeration which offers the FlashLayout
alt setting alone; the second follows the file arriving. The output is
derived from the code, not captured from a board::

    STM32MP> stm32prog usb 0
    DFU alt info setting: done
    partitions on mmc0: done
    Erasing fip on mmc 0: done
    DFU alt info setting: done
    Phase=END
    Download done

Where the host asks for a reset once it has finished, which
STM32CubeProgrammer does for an update it is told to reboot from, two more
lines follow and the board restarts::

    Reset requested
    Reset...
    resetting ...

An unknown link is reported before the usage message::

    STM32MP> stm32prog eth 0
    not supported link=eth
    stm32prog - start communication with tools STM32CubeProgrammer

    Usage:
    stm32prog <link> <dev> [<addr>] [<size>]
      <link> = serial|usb
      <dev>  = device instance
      <addr> = address of flashlayout
      <size> = size of flashlayout (optional for image with STM32 header)

Configuration
-------------

The command is only available if CONFIG_CMD_STM32PROG=y, which is set by the
STM32MP defconfigs. CONFIG_CMD_STM32PROG_SERIAL and CONFIG_CMD_STM32PROG_USB
choose the links, CONFIG_CMD_STM32PROG_OTP adds the virtual OTP partition
the host uses to fuse the SoC, and the DFU options the command selects
provide the mediums it can write to.

Return value
------------

The return value $? is 0 (true) once the host has finished and the command
has done whatever the layout asked of it. It is 1 (false) when the link is
not one the build supports, when the number of arguments is wrong, when the
address given is 0, when the DFU set-up fails or when the serial device
cannot be opened.

An error met while the host is connected does not end the command: it is
reported to the host, which decides whether to carry on.

See also
--------

* :doc:`dfu<../dfu>` for the framework this command transfers with, and for
  driving a plain DFU session from the host instead
* :doc:`gpt<../gpt>` for the partition table the command writes on a full MMC
  update
* :doc:`bootm<../bootm>` and :doc:`bootz<../bootz>` for booting a kernel the
  host has loaded into RAM
* :doc:`source<../source>` for running a U-Boot script the host has loaded
* :doc:`mtd<../mtd>` for the NAND and NOR partitions the layout can name
* :doc:`stm32key<stm32key>` for programming the same SoC's keys from the
  command line, which this command's virtual OTP partition does from the
  host
