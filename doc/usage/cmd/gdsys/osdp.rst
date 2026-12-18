.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: osdp (command)

osdp command
============

Synopsis
--------

::

    osdp <pos_x> <pos_y> <color> <text>

Description
-----------

The osdp command writes text into the on-screen display memory of a Guntermann
& Drunck board. It is the legacy form of the :doc:`osd print<../osd>`
sub-command and, like :doc:`osdw<osdw>`, writes every OSD device the board has
rather than one device selected beforehand. Gazerbeam carries four of them, two
per FPGA, so a single osdp puts the same text on all four displays.

The text is one argument, so anything containing a space has to be quoted. Each
character is stored with the given colour beside it, which is what
:doc:`osdw<osdw>` writes by hand. The meaning of the colour is the FPGA's; only
its low byte is used.

The display is at most 64 characters wide, so text longer than that is
truncated rather than refused — the rest could not have been shown. Nothing is
printed when the write succeeds.

pos_x, pos_y
    position of the first character cell, hexadecimal, counted from the top
    left

color
    colour to draw the text in, hexadecimal. The meaning is specific to the
    FPGA

text
    text to write, as a single argument

Example
-------

This writes a heading near the top left of every OSD::

    => osdp 2 1 1 "OSD menu"
    =>

Text which would run past the end of the video memory is refused by the driver,
which names the device it stopped on. How far that is depends on the size the
FPGA reports, which for the largest OSD is 64 by 32 cells::

    => osdp 3c 1f 1 hello
    Could not print string to osd fpga0_video0

All four arguments are required::

    => osdp 2 1 1
    osdp - write ASCII buffer to osd memory

    Usage:
    osdp [pos_x] [pos_y] [color] [text] - write ASCII buffer to osd memory

The example output is derived from the code, since no Guntermann & Drunck
board is available to capture it from.

Configuration
-------------

The command is available if CONFIG_GDSYS_LEGACY_OSD_CMDS=y and CONFIG_OSD=y.
The first option can only be set on a Gazerbeam board, where it defaults to y,
and it provides :doc:`osdw<osdw>` and :doc:`osdsize<osdsize>` as well.

Return value
------------

The return value $? is 0 (true) if the text was written to every OSD device.
It is 1 (false) if a driver refuses the write, which it does when the text
would run past the end of its video memory.

A missing argument is reported as a usage error, which is also 1 (false).

The command also succeeds, having written nothing, when the board has no OSD
device at all: it walks whatever the UCLASS_VIDEO_OSD uclass holds and an empty
uclass gives it nothing to do.

See also
--------

* :doc:`osdw<osdw>` for writing raw data rather than text
* :doc:`osdsize<osdsize>` for setting the size of the display in characters
* :doc:`osd<../osd>` for the generic command, which writes one selected OSD
