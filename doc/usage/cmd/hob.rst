.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hob (command)

hob command
===========

Synopsis
--------

::

    hob [-v] [seq]

Description
-----------

The hob command shows the Hand-Off Block (HOB) list, a chain of records which
firmware running before U-Boot leaves in memory to describe what it set up.
U-Boot reads it to find the size and layout of DRAM, the framebuffer the
graphics init chose and the memory-reference-code data to cache for the next
boot, so the list is the only account of what the earlier firmware did.

The list is produced either by an Intel Firmware Support Package (FSP), which
U-Boot calls itself, or by a Slim Bootloader which ran before it. Each record
starts with a type and a length, and the length is what links the list
together: the next record sits immediately after this one, and a record of
type *\*EOH\** ends the list and is not shown.

The listing has one line per record:

\#
    Record number, counting from zero, in hex. This is the number to give as
    *seq*.

Address
    Address of the record itself

Type
    Record type, named where the type is known:

    ==========  =============================================================
    Name        Meaning
    ==========  =============================================================
    Hand-off    The list's own header, which holds the version and the bounds
                of the memory the records describe
    Mem Alloc   A region of memory the earlier firmware has already allocated
    Res Desc    A fixed resource, such as DRAM or a memory-mapped device
    GUID Ext    Data whose format is identified by the GUID which follows
    FV, FV2     A firmware volume
    CPU         The number of address bits the CPU decodes
    Mem Pool    Memory the earlier firmware allocated for its own use
    Load PEIM   A module the earlier firmware loaded
    Capsule     An update capsule passed on to the next stage
    ==========  =============================================================

    An unknown type is shown as *\*Invalid\**, and an unused record as
    *\*Unused\**.

Len
    Length of the record in bytes, in hex, including its header

GUID
    For the three types which start with a GUID — Mem Alloc, Res Desc and
    GUID Ext — the GUID is shown, by name if the command knows it and
    otherwise as a UUID string. Other types show *Not Available*, since the
    bytes there are not a GUID.

-v
    Show the detail of each record as well, under its line. Only the resource
    descriptor has anything to show: its base address, length, end address and
    resource type.

seq
    Show only the record with this number, read as hex. All of them are shown
    by default. The list's address and the heading are printed either way.

Example
-------

This is the list on an Intel Minnowboard MAX, whose Bay Trail FSP produces it,
captured from the minnowmax board in the lab, where test/py/tests/test_fsp.py
runs the command. The records, their order and their lengths come from the
FSP, so they differ between boards and between FSP releases::

    => hob
    HOB list address: 0x7bb20000

    #  | Address  | Type      | Len  |                                 GUID
    ---|----------|-----------|------|-------------------------------------
    00 | 7bb20000 | Hand-off  | 0038 |                        Not Available
    01 | 7bb20038 | GUID Ext  | 00b8 |                      PCD database ea
    02 | 7bb200f0 | GUID Ext  | 00f8 |                      PCD database 9b
    03 | 7bb201e8 | GUID Ext  | 1678 | 80dbd530-b74c-4f11-8c03-418665532831
    04 | 7bb21860 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
    05 | 7bb21890 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
    06 | 7bb218c0 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
    07 | 7bb218f0 | Res Desc  | 0030 |                                  FSP
    08 | 7bb21920 | Res Desc  | 0030 |                                 TSEG
    09 | 7bb21950 | Res Desc  | 0030 | 9c7c3aa7-5332-4917-82b9-56a5f3e62a07
    0a | 7bb21980 | GUID Ext  | 1678 |                                  NVS
    0b | 7bb22ff8 | Mem Alloc | 0030 |                          Alloc stack
    0c | 7bb23028 | Mem Alloc | 0030 |                            zero-guid
    0d | 7bb23058 | Mem Alloc | 0030 |                            zero-guid
    0e | 7bb23088 | GUID Ext  | 4018 | bbcff46c-c8d3-4113-8985-b9d4f3b3f64e
    0f | 7bb270a0 | Mem Pool  | 0038 |                        Not Available
    10 | 7bb270d8 | Mem Alloc | 0030 |                            zero-guid
    11 | 7bb27108 | GUID Ext  | 01b0 |                        PEIM Init DXE
    12 | 7bb272b8 | Mem Alloc | 0030 |                            zero-guid
    ...
    33 | 7bb27848 | Mem Pool  | 0208 |                        Not Available
    34 | 7bb27a50 | Mem Alloc | 0030 |                            zero-guid
    35 | 7bb27a80 | Mem Pool  | 0120 |                        Not Available
    =>

This board's list has 54 records; the thirty-two left out above are more of
the same Mem Alloc and Mem Pool records, which is most of any list. The GUID
Ext records named NVS and PCD database hold the memory-reference-code data
and the firmware's own settings, which is why they are so much longer than
the rest. A GUID the command does not know is shown as a UUID string, so a
list is mostly named records on a board whose GUIDs U-Boot has heard of and
mostly UUIDs on one it has not.

A single record can be picked out by its number::

    => hob 0
    HOB list address: 0x7bb20000

    #  | Address  | Type      | Len  |                                 GUID
    ---|----------|-----------|------|-------------------------------------
    00 | 7bb20000 | Hand-off  | 0038 |                        Not Available
    =>

*-v* adds a line under each resource descriptor saying what it covers. These
are records 04 to 09 of the same board's *hob -v* listing, which is where
U-Boot learns that the board has 2GB of DRAM and which parts of it the
earlier firmware has kept for itself::

    04 | 7bb21860 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
         base = 00000000, len = 000a0000, end = 000a0000, type = 0 (System)
    05 | 7bb21890 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
         base = 000a0000, len = 00060000, end = 00100000, type = 5 (Reserved)
    06 | 7bb218c0 | Res Desc  | 0030 | 5aa55aa5-5aa5-5aa5-a55a-a55aa55aa55a
         base = 00100000, len = 7ba00000, end = 7bb00000, type = 0 (System)
    07 | 7bb218f0 | Res Desc  | 0030 |                                  FSP
         base = 7bb00000, len = 00200000, end = 7bd00000, type = 5 (Reserved)
    08 | 7bb21920 | Res Desc  | 0030 |                                 TSEG
         base = 7bd00000, len = 00100000, end = 7be00000, type = 5 (Reserved)
    09 | 7bb21950 | Res Desc  | 0030 | 9c7c3aa7-5332-4917-82b9-56a5f3e62a07
         base = 7be00000, len = 04200000, end = 80000000, type = 5 (Reserved)

The resource types are System, Memory-mapped I/O, I/O, Firmware device,
Memory-mapped I/O port, Reserved and I/O reserved, in that order; anything
else is shown as *unknown*.

A board with a newer FSP produces a longer list. The Chromebook Coral, whose
Apollo Lake FSP follows the 2.x specification, has 111 records and shows
types this one does not, among them Variable NVS, SMBIOS memory and SMM PEI
SMRAM; the record number is printed with *%02x*, so a board with more than
255 records uses a wider field for the rest of its listing.

Configuration
-------------

The command is only available if CONFIG_USE_HOB=y, and only on x86, since the
HOB list is reached through the x86 global data. CONFIG_HAVE_FSP selects it,
as does the Slim Bootloader support, so a board which gets its DRAM set up by
either of those has the command.

Return value
------------

The return value $? is 0 (true) whenever the listing is shown: the command
reports what it finds and has no failure of its own. A record number which no
record has prints the heading and nothing under it.

An option other than *-v*, or more than two arguments, shows the usage message
and returns 1 (false).

See also
--------

* :doc:`fsp<fsp>` for the Firmware Support Package which produces the list on
  most of these boards
* :doc:`cbsysinfo<cbsysinfo>` for the same sort of hand-off information when
  U-Boot is started by coreboot instead
* :doc:`mtrr<mtrr>` for the cache behaviour of the memory ranges a resource
  descriptor describes
