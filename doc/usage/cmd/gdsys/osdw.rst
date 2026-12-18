.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: osdw (command)

osdw command
============

Synopsis
--------

::

    osdw <pos_x> <pos_y> <buffer> [<count>]

Description
-----------

The osdw command writes raw data into the on-screen display memory of a
Guntermann & Drunck board. It is the legacy form of the
:doc:`osd write<../osd>` sub-command and differs from it in one way: it writes
every OSD device the board has, rather than one device selected beforehand.
Gazerbeam carries four of them, two per FPGA, so a single osdw puts the same
data on all four displays.

The data is given as hex digits, two per byte, so there must be an even number
of them. The FPGA stores two bytes per character cell, the character first and
its colour second, so a four-digit buffer fills one cell. With a count the
buffer is written that many times, one cell after another along the row, which
is how a run of identical cells is drawn.

Nothing is printed when the write succeeds.

pos_x, pos_y
    position of the first character cell, hexadecimal, counted from the top
    left

buffer
    data to write, as hex digits, two per byte

count
    number of times to write the buffer, hexadecimal. Defaults to 1

Example
-------

This draws a row of 16 dashes across the top of every OSD. The cell is the
character 0x2d ('-') in colour 0x01, repeated 0x10 times::

    => osdw 0 0 2d01 10
    =>

A buffer which is not hexadecimal is refused before anything is written::

    => osdw 0 0 zzzz
    Hexadecimal input contained invalid characters

So is one with an odd number of digits, which cannot be a whole number of
bytes::

    => osdw 0 0 2d0
    osdw - write 8-bit hex encoded buffer to osd memory

    Usage:
    osdw [pos_x] [pos_y] [buffer] [count] - write 8-bit hex encoded buffer to osd memory

A write which would run off the end of the video memory is refused by the
driver, which names the device it stopped on::

    => osdw 3f 1f 2d01 10
    Could not write to video mem on osd fpga0_video0

The example output is derived from the code, since no Guntermann & Drunck
board is available to capture it from.

Configuration
-------------

The command is available if CONFIG_GDSYS_LEGACY_OSD_CMDS=y and CONFIG_OSD=y.
The first option can only be set on a Gazerbeam board, where it defaults to y,
and it provides :doc:`osdp<osdp>` and :doc:`osdsize<osdsize>` as well.

Return value
------------

The return value $? is 0 (true) if the data was written to every OSD device.
It is 1 (false) if the buffer contains something other than hex digits, if the
memory for it cannot be allocated, or if a driver refuses the write, which it
does when the data would run past the end of its video memory.

A missing argument, or a buffer with an odd number of hex digits, is reported
as a usage error, which is also 1 (false).

The command also succeeds, having written nothing, when the board has no OSD
device at all: it walks whatever the UCLASS_VIDEO_OSD uclass holds and an empty
uclass gives it nothing to do.

See also
--------

* :doc:`osdp<osdp>` for writing text rather than raw data
* :doc:`osdsize<osdsize>` for setting the size of the display in characters
* :doc:`osd<../osd>` for the generic command, which writes one selected OSD
