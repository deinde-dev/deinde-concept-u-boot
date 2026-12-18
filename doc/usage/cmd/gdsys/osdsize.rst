.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: osdsize (command)

osdsize command
===============

Synopsis
--------

::

    osdsize <size_x> <size_y>

Description
-----------

The osdsize command sets the size of the on-screen display of a Guntermann &
Drunck board, in characters. It is the legacy form of the
:doc:`osd size<../osd>` sub-command and, like :doc:`osdw<osdw>` and
:doc:`osdp<osdp>`, it sets every OSD device the board has rather than one
device selected beforehand. Gazerbeam carries four of them, two per FPGA, so a
single osdsize resizes all four displays.

The driver re-centres the OSD on the output as it goes, from the character cell
size of 12 by 18 pixels and the resolution the display is running at, which for
Gazerbeam is 640 by 480. The contents are left where they are, so a resize
moves the existing text about rather than clearing it.

The size is limited to 53 characters across and 26 down, which is as much as
fits in a 640 by 480 output, and neither may be zero. Nothing is printed when
the size is set.

size_x, size_y
    size of the display in characters, hexadecimal

Example
-------

This makes every OSD 32 characters across and 5 down::

    => osdsize 20 5
    =>

A size the driver cannot use is refused, and the device it stopped on is
named. Here 0x40 is 64 characters, past the 53 which fit::

    => osdsize 40 5
    Could not set size on osd fpga0_video0

Both arguments are required::

    => osdsize 20
    osdsize - set OSD XY size in characters

    Usage:
    osdsize [size_x] [size_y] - set OSD XY size in characters

The example output is derived from the code, since no Guntermann & Drunck
board is available to capture it from.

Configuration
-------------

The command is available if CONFIG_GDSYS_LEGACY_OSD_CMDS=y and CONFIG_OSD=y.
The first option can only be set on a Gazerbeam board, where it defaults to y,
and it provides :doc:`osdw<osdw>` and :doc:`osdp<osdp>` as well.

Return value
------------

The return value $? is 0 (true) if the size was set on every OSD device. It is
1 (false) if a driver refuses the size, which it does when either value is zero
or larger than the display can show.

A missing argument is reported as a usage error, which is also 1 (false).

The command also succeeds, having done nothing, when the board has no OSD
device at all: it walks whatever the UCLASS_VIDEO_OSD uclass holds and an empty
uclass gives it nothing to do.

See also
--------

* :doc:`osdw<osdw>` for writing raw data to the display
* :doc:`osdp<osdp>` for writing text to the display
* :doc:`osd<../osd>` for the generic command, which sizes one selected OSD
