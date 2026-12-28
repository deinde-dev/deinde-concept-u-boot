.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fd_write (command)

fd_write command
================

Synopsis
--------

::

    fd_write

Description
-----------

The fd_write command writes a set of factory-data values to the SPI NOR
flash of the GARDENA smart Gateway. The factory data holds the board's two
MAC addresses and three module identifiers, and is programmed on the
production line; the command exists so that a board which left the line
without it, or with it wrong, can be given values good enough to work with.

The board reads the same area during start-up, in
gardena_mt7688_setup_factory_env(), and copies what it finds into the
*wifiaddr*, *ethaddr*, *linuxmoduleid*, *linuxmodulehqvid* and
*linuxmoduleunielecid* environment variables, saving the environment when any of
them changes. Those messages, each starting ``F-Data:``, are what shows whether
the area is programmed at all.

The command reads the whole 64KB factory-data sector at 0xd0000 into memory,
fills in the fields it owns, erases the sector and writes it back, so
anything else in that sector is kept. The values it writes are:

* the magic and a version of 1, which is what the start-up code checks
* *wifiaddr* and *ethaddr* as they are in the environment, or a random MAC
  address for either one which is not set there
* the three module identifiers as they are in the environment, or a random
  UUID for any which is not set

So running the command on a board which has already booted writes back the
values the environment is carrying, and running it on a blank board invents
all five. The identifiers are stored without a terminating null, which is
why the command prints them to a fixed width.

The command takes no arguments; anything given shows the usage message. The
SPI flash it writes is the one named by CONFIG_SF_DEFAULT_BUS,
CONFIG_SF_DEFAULT_CS, CONFIG_SF_DEFAULT_SPEED and CONFIG_SF_DEFAULT_MODE,
which is also where the environment lives, although in a different sector —
board.c refuses to build if the two overlap.

.. warning::

   This erases and rewrites a sector of the board's SPI NOR flash, which on
   a properly programmed board holds its identity. There is no confirmation
   and no way back.

Example
-------

Programming a blank board, where every value is invented::

    => fd_write
    New factory-data values:
    wifiaddr=ba:3f:11:7c:20:48
    ethaddr=6e:c4:92:05:d3:1a
    linuxmoduleid=0b1f3d84-5c27-4ae9-91d0-7f26a85c3b47
    linuxmodulehqvid=e7a2c650-38bd-4f12-a9c3-16d40b7e8925
    linuxmoduleunielecid=4d93f201-7b6e-48ca-85f7-2c0a19de63b8
    F-Data:factory-data values written to SPI NOR flash

The MAC addresses are random on each run until the environment carries
them, so the board's identity changes every time it is programmed this way.

Where the flash cannot be reached the command stops before touching
anything::

    => fd_write
    F-Data:Unable to access SPI NOR flash

The output above is worked out from the code rather than captured: the
smart Gateway is not a board this documentation can be built and run on.

Configuration
-------------

The command is built with the board and has no CONFIG option of its own, so
every build of gardena-smart-gateway-mt7688_defconfig has it. Only U-Boot
proper offers it: the command-table entry is left out of the xPL phases.

Return value
------------

The return value $? is 0 (true) when the sector has been written, and
1 (false) when the buffer cannot be allocated, the SPI flash cannot be
probed, or the read, the erase or the write fails. Each of those prints a
message of its own, and the driver's error number with it where there is
one.

See also
--------

* :doc:`sf<../sf>` for reading, erasing and writing the same SPI NOR flash
  by hand, including the rest of the factory-data sector
* :doc:`env<../env>` for the variables the start-up code sets from the
  factory data, and which this command reads back
* :doc:`uuid<../uuid>` for generating a UUID without writing anything
