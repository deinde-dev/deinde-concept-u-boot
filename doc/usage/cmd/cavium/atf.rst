.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: atf (command)

atf command
===========

Synopsis
--------

::

    atf readmmc <addr> <offset> <size>
    atf readnor <addr> <offset> <size>
    atf writemmc <addr> <offset> <size>
    atf writenor <addr> <offset> <size>
    atf erasenor <offset> <size>
    atf part
    atf nodes
    atf dramsize <node>
    atf envcount
    atf envstring <index>
    atf ver
    atf uid

Description
-----------

The atf command issues the ThunderX Secure Monitor Calls which Trusted
Firmware-A provides on a Cavium ThunderX board. The firmware owns the boot
media there, so these calls are how U-Boot reads and writes the eMMC and the
NOR flash it was loaded from, and how it asks about the hardware it is
running on. The same calls are made from C by the board code; this command
is a way of making them by hand.

The function IDs are listed in include/cavium/thunderx_svc.h and the
wrappers in board/cavium/thunderx/atf.c. The *addr* argument is read as hex,
like an address anywhere else in U-Boot, but *offset*, *size*, *node* and
*index* are read as **decimal**.

readmmc <addr> <offset> <size>
    read *size* bytes from the eMMC at *offset* into memory at *addr*

readnor <addr> <offset> <size>
    read *size* bytes from the NOR flash at *offset* into memory at *addr*

writemmc <addr> <offset> <size>
    write *size* bytes from memory at *addr* to the eMMC at *offset*

writenor <addr> <offset> <size>
    write *size* bytes from memory at *addr* to the NOR flash at *offset*

erasenor <offset> <size>
    erase the NOR flash at *offset*. The size must be given but is not
    passed on: the firmware call takes an offset only, so the firmware
    decides how much it erases

part
    show the partition table the firmware keeps for the boot media. The
    partition types it reports are NBL1FW (the first-stage boot loader),
    BL2_BL31 (the firmware itself), BOOTLDR (U-Boot or UEFI), KERNEL and
    DEVTREE; anything else is shown as UNKNOWN

nodes
    show the number of nodes, which is the number of sockets the firmware
    has brought up

dramsize <node>
    show the size of the DRAM attached to *node*, in Mbytes

envcount
    show how many environment strings the firmware holds. These are the
    firmware's own, not U-Boot's

envstring <index>
    show environment string *index*. The firmware returns the string in four
    registers, so it is at most 32 bytes long

ver
    show the version of the Arm standard service call set and of the
    ThunderX OEM one

uid
    accepted, but prints nothing: the function which handles it has an empty
    body, and the help text does not list it

The offset of a read or a write is passed to the firmware as its block
address, so what it means depends on the device and on the firmware itself.

Example
-------

This shows the firmware's partition table on a single-socket board::

    => atf part
    Partition count: 5

          Type       Size     Offset
        NBL1FW     262144          0
      BL2_BL31     524288      40000
       BOOTLDR    1048576      c0000
        KERNEL   16777216     1c0000
       DEVTREE      65536    11c0000

The sizes are decimal and the offsets hex, as the firmware reports them.

This asks about the firmware and the hardware::

    => atf ver
    ARM Std FW version: 0.1
    ThunderX OEM ver: 0.1
    => atf nodes
    Nodes count: 1
    => atf dramsize 0
    DRAM size: 16384 Mbytes

This reads the firmware's environment. What the strings hold is up to the
firmware; here there is one and it names the board::

    => atf envcount
    Number of environment strings: 1
    => atf envstring 0
    Environment string 0: BOARD=thunderx-88xx

An index the firmware does not have shows what it returned instead::

    => atf envstring 9
    Return code: -1

This copies 512 bytes of the NOR flash into memory at 0x20000000. A read, a
write and an erase print nothing of their own, so :doc:`md<../md>` is the
way to see what arrived::

    => atf readnor 20000000 0 512
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_ATF=y, which is the default on
the ThunderX 88xx board.

Return value
------------

The return value $? is 0 (true) for every sub-command the command
recognises, and 1 (false) for anything else, in which case the command shows
its usage message. The result of a read, a write or an erase is not checked,
so a call the firmware refuses still reports success; only *envstring*
shows the firmware's return code when it fails.

See also
--------

* :doc:`smc<../smc>` for issuing a Secure Monitor Call by function ID, which
  is the same mechanism without the wrappers
* :doc:`sf<../sf>` for SPI NOR flash reached through U-Boot's own driver
  rather than through the firmware
* :doc:`mmc<../mmc>` for an MMC device reached through U-Boot's own driver
