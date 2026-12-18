.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dpll_info (command)

dpll_info command
=================

Synopsis
--------

::

    dpll_info

Description
-----------

The dpll_info command identifies the two DPLLs of the Nodebox v3, a carrier
board built around an NXP LX2160A, and reports whether each of them came up.
The board uses a Microchip ZL30733 and a ZL30643, which share the ZL3073x
register protocol, to generate the reference clocks the SerDes and the
timing interfaces need, so a part which does not answer explains a board
whose networking never comes up.

The same report is printed once during start-up, at EVT_LAST_STAGE_INIT,
just before the prompt. The command is there to ask for it again.

For each DPLL the command reads a handful of read-only descriptor registers
over SPI and prints:

* the expected part name and the SPI bus and chip select it is on. The
  ZL30733 is on bus 0 chip select 0 and the ZL30643 on bus 2 chip select 1

* the info register, with the part's identity in its low seven bits and, in
  its top bit, whether the part booted its register profile from the EEPROM
  or came up with the MCU defaults

* the device id and the revision

* the six bytes of firmware version, and the reset-status register

The command writes nothing but the page-select register, which it sets to
page 0 so that the descriptor registers are the ones addressed. The profile
the DPLL loaded at power-on is left alone, which is what makes this safe to
run at any time.

The identity and the device id are checked for plausibility, and a part
whose registers read back as all-zeroes or all-ones — the two things an
absent or held-in-reset part gives — is reported with a hint saying what to
look at on the board.

Example
-------

Both DPLLs answering, the first having loaded its profile from the EEPROM::

    => dpll_info
    DPLL: ZL30733 @ spi0:0  info=0xa1 (EEPROM boot) id=0x0e05 rev=0x03
          fw_ver=01:00:00:00:00:00  reset_status=0x00
    DPLL: ZL30643 @ spi2:1  info=0x21 (MCU default boot) id=0x0e03 rev=0x03
          fw_ver=01:00:00:00:00:00  reset_status=0x00

A part which is on the bus but reads back as nothing::

    => dpll_info
    DPLL: ZL30733 @ spi0:0  info=0x00 (MCU default boot) id=0x0000 rev=0x00
          fw_ver=00:00:00:00:00:00  reset_status=0x00  [implausible; check PROG_DPLL_EN mux]

A bus which is not there at all::

    => dpll_info
    DPLL: ZL30643 spi2:1 not reachable (-19)

Configuration
-------------

The command is part of the board code rather than of a command Kconfig
symbol of its own. It is built for the Nodebox v3 alone, through
CONFIG_TARGET_NBXV3.

Return value
------------

The return value $? is set to 0 (true) if both DPLLs answered with
plausible register contents, and to 1 (false) if either did not. Both are
probed and printed in each case.

See also
--------

* :doc:`lx2160_serdes` for the SerDes blocks these DPLLs clock, whose live
  protocol configuration is read the same read-only way
* :doc:`clocks<../clocks>` for listing the clocks the SoC itself provides
