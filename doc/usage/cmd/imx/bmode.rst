.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: bmode (command)

bmode command
=============

Synopsis
--------

::

    bmode <mode> [noreset]
    bmode getprisec

Description
-----------

The bmode command tells the boot ROM of an i.MX part where to look for an
image on the next boot. The ROM normally takes that from the BOOT_CFG pins,
which are strapped on the board and cannot be changed from software; i.MX5,
i.MX6 and i.MX7 therefore let the ROM read a register instead, and this
command writes it.

On i.MX6 and i.MX7 the value goes into the SRC GPR9 register, with the
override bit set in GPR10, and the part is then reset. The ROM finds the bit
set, reads GPR9 in place of the pins, and boots from whatever it describes.
The registers survive a warm reset, so the choice outlives the restart the
command performs; it does not survive a power cycle, which is what makes the
command safe to use.

The usual reason to use it is to reach the ROM's USB downloader after a board
has been left in a state where U-Boot still runs but the image on the boot
media is broken: ``bmode usb`` resets the board straight into the downloader,
where a host tool can load a fresh image. ``bmode normal`` puts the override
back.

mode
    the name of a boot mode. The list is built at run-time and differs from
    board to board, so it is shown by ``help bmode`` rather than written here.
    An i.MX6 part offers *normal*, *usb*, *sata*, *ecspi1:0* to *ecspi3:3* and
    *esdhc1* to *esdhc4*; an i.MX7 part offers *normal*, *usb*, *primary* and
    *secondary*; and the board adds its own names, usually friendlier ones
    such as *mmc0* for the slot the board actually boots from.

noreset
    set the registers but do not reset the board. The reset then happens
    whenever the board is next restarted, which is useful when more has to be
    done before rebooting.

Note that *normal* has a configuration value of zero and the command resets
the board only for a non-zero value, so ``bmode normal`` clears the override
and returns without resetting, with or without *noreset*. The next reset then
boots from the pins, as it would have done anyway.

bmode getprisec
~~~~~~~~~~~~~~~

This reports whether the part is set to boot from its secondary image rather
than its primary one, as the return value rather than as a message: 0 (true)
for the primary image and 1 (false) for the secondary. It is meant for a
script, which can read it with ``if bmode getprisec; then``.

i.MX7 and i.MX8M answer this from the hardware. On i.MX5 and i.MX6 nothing
implements it, so the weak default reports the primary image whatever the
part is doing.

Example
-------

The mode list is the board's, so ``help bmode`` is the way to see what a
particular board accepts. This is a Boundary Devices Nitrogen6X, which adds
*mmc0* and *mmc1* to the i.MX6 list. The output is derived from the code
rather than captured, since these boards cannot be run in a test lab::

    => help bmode
    bmode - mmc0|mmc1|normal|usb|sata|ecspi1:0|ecspi1:1|ecspi1:2|ecspi1:3|ecspi3:0|ecspi3:1|ecspi3:2|ecspi3:3|esdhc1|esdhc2|esdhc3|esdhc4 [noreset]
    bmode - getprisec

    Usage:
    bmode

This resets the board into the ROM's USB downloader::

    => bmode usb
    resetting ...

This arms the same choice without resetting, so that the board can be shut
down tidily first::

    => bmode usb noreset
    => reset
    resetting ...

Configuration
-------------

The command is available if CONFIG_CMD_BMODE=y, which is the default on
i.MX5, i.MX6, i.MX7, i.MX8M and i.MX95.

The mode list comes from two places, and both are optional. The SoC list is
``soc_boot_modes[]``, which i.MX5, i.MX6 and i.MX7 define; the board list is
passed to ``add_board_boot_modes()`` from the board code, usually in a spy for
EVT_BOARD_LATE_INIT or EVT_MISC_INIT_R. Neither list exists on i.MX8M or i.MX95,
where the list is therefore empty and the only sub-command which does anything
is ``bmode getprisec``; the register write is likewise built for i.MX53, i.MX6
and i.MX7 alone. A board which calls ``add_board_boot_modes()`` with NULL gets
the SoC list on its own.

Until a board calls that function the command's short help is unset. The
``help`` listing skips a command with no short help, so bmode does not appear
in it at all on such a board, and ``help bmode`` shows ``<NULL>`` where the
mode list belongs.

Return value
------------

The return value $? is 0 (true) when the registers have been written, and
when ``bmode getprisec`` finds the part set to boot its primary image. It is
1 (false), with the usage message shown, when the mode is not one the board
offers, when a second argument is given which is not *noreset*, or when no
mode is given at all. ``bmode getprisec`` returns 1 for the secondary image,
which is a report rather than a failure.

Where the command resets the board it does not return at all.

See also
--------

* :doc:`reset<../reset>` for the reset this command performs, and for
  restarting the board without changing the boot source
* :doc:`bootcount<../bootcount>` for the counter which decides between the
  primary and secondary images on some boards
* :doc:`qb<qb>` for the i.MX DDR Quick Boot data, which is held on the device
  the ROM boots from
* :doc:`cpld<../cpld>` for the same choice on an NXP QorIQ board, where a CPLD
  rather than the boot ROM selects the device
* :doc:`qixis_reset<../nxp/qixis_reset>` for the same idea on an NXP QorIQ or
  Layerscape development board, where an FPGA sequencer picks the device
