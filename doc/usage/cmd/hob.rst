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

This shows the list on an Intel Minnowboard MAX, whose Bay Trail FSP produces
it. The records, their order and their lengths come from the FSP, so they
differ between boards and between FSP releases::

    => hob
    HOB list address: 0x79f1e000

    #  | Address  | Type      | Len  |                                 GUID
    ---|----------|-----------|------|-------------------------------------
    00 | 79f1e000 | Hand-off  | 0038 |                        Not Available
    01 | 79f1e038 | Res Desc  | 0030 |                            zero-guid
    02 | 79f1e068 | Res Desc  | 0030 |                            zero-guid
    03 | 79f1e098 | Res Desc  | 0030 |                                 TSEG
    04 | 79f1e0c8 | Res Desc  | 0030 |                                  FSP
    05 | 79f1e0f8 | Mem Alloc | 0030 |                          Alloc stack
    06 | 79f1e128 | GUID Ext  | 2318 |                                  NVS
    07 | 79f20440 | GUID Ext  | 0048 |                        Graphics info
    08 | 79f20488 | FV        | 0018 |                        Not Available
    09 | 79f204a0 | CPU       | 0010 |                        Not Available
    =>

The GUID Ext record named NVS holds the memory-reference-code data, which is
why it is so much longer than the rest.

A single record can be picked out by its number, and *-v* then shows what the
resource descriptor covers::

    => hob -v 1
    HOB list address: 0x79f1e000

    #  | Address  | Type      | Len  |                                 GUID
    ---|----------|-----------|------|-------------------------------------
    01 | 79f1e038 | Res Desc  | 0030 |                            zero-guid
         base = 00000000, len = 7a000000, end = 7a000000, type = 0 (System)

    =>

The resource types are System, Memory-mapped I/O, I/O, Firmware device,
Memory-mapped I/O port, Reserved and I/O reserved, in that order; anything
else is shown as *unknown*.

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
