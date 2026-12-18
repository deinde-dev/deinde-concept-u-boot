.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: syno (command)

syno command
============

Synopsis
--------

::

    syno populate_env
    syno clk_gate get
    syno clk_gate set <name> <state>

Description
-----------

The syno command deals with the two things which are specific to the
Synology DS414, a four-bay NAS built on a Marvell Armada XP part: the vendor
data which Synology writes into the SPI flash at the factory, and the clock
gating of the SoC's own peripherals.

populate_env
------------

This reads the vendor data out of the SPI flash and puts it into the
environment, so that the board comes up with the MAC addresses and the
serial number it left the factory with. It reads the 64 KiB at offset
0x7d0000 of the default SPI flash — the sector below the environment — into
memory at 0x80000, and parses it as:

* up to four Ethernet addresses, each seven bytes: six bytes of address
  followed by a checksum byte, which is the sum of the six. They become
  *ethaddr*, *eth1addr*, *eth2addr* and *eth3addr*. An all-zero entry is
  taken as an empty slot and skipped, and one whose checksum does not match
  is reported and skipped
* the serial number, at offset 32, in either of two formats. The current one
  is tagged, as ``SN=<serial>,CHK=<checksum>``, where the checksum is the
  decimal sum of the bytes of the serial number; the older one is ten bytes
  followed by a checksum byte. It becomes *SN*

The variables are only set in memory, so :doc:`saveenv<../saveenv>` is
needed to keep them. Note the command writes them over whatever is already
there.

clk_gate
--------

The Armada XP gates the clock of each of its peripherals through a bit of
the power management control register, and this sub-command reads and writes
that register directly.

get
    show every gate and whether it is on or off

set <name> <state>
    turn the named gate on or off. The state is on unless it starts with a
    '0', so 'set sdio 0' turns the SDIO clock off and anything else turns it
    on

The names are the ones the register defines: audio, ge0 to ge3, pcie00 to
pcie03, pcie10 to pcie13, pcie20, pcie30, bp, sata0_link, sata0_core,
sata1_link, sata1_core, lcd, sdio, usb0 to usb2, idma, xor0, xor1, crypto
and tdm. A name which is not in that list is reported, and the command then
shows its usage message.

Turning a clock off takes the peripheral behind it away from whatever is
using it, U-Boot included, so this is a sub-command for bringing up the
board rather than one to use while it is running.

Example
-------

This populates the environment on a board with two Ethernet addresses and a
serial number in the older format::

    => syno populate_env
    parsed ethaddr = 00:11:32:2c:f1:1a
    parsed eth1addr = 00:11:32:2c:f1:1b
    parsed SN = C7LWN01234

The flash probe prints a line of its own above that the first time the
device is used. An address whose checksum does not match is called out and
the rest are still parsed::

    => syno populate_env
    parsed ethaddr = 00:11:32:2c:f1:1a
    Invalid MAC address for interface 1!
    parsed SN = C7LWN01234

This shows the clock gating::

    => syno clk_gate get
    Clock Gating:
    audio:		OFF
    ge3:		OFF
    ge2:		OFF
    ge1:		ON
    ge0:		ON
    pcie00:		ON
    pcie01:		OFF
    pcie02:		OFF
    pcie03:		OFF
    pcie10:		ON
    pcie11:		OFF
    pcie12:		OFF
    pcie13:		OFF
    bp:		ON
    sata0_link:		ON
    sata0_core:		ON
    lcd:		OFF
    sdio:		OFF
    usb0:		ON
    usb1:		ON
    usb2:		OFF
    idma:		ON
    xor0:		ON
    crypto:		ON
    tdm:		OFF
    pcie20:		OFF
    pcie30:		OFF
    xor1:		ON
    sata1_link:		ON
    sata1_core:		ON

A name the register does not have is refused::

    => syno clk_gate set frobnicate 1
    Error: name 'frobnicate' not known
    syno - Synology specific commands

    Usage:
    syno populate_env                 - Read vendor data from SPI flash into environment
    clk_gate (get|set name 1|0)  - Manage clock gating

Configuration
-------------

The command is built on the DS414 whenever U-Boot proper is built; it has no
CONFIG of its own.

Return value
------------

The return value $? is 0 (true) on success and 1 (false) if *populate_env*
cannot probe the flash, map its buffer or read the data, or if the serial
number is missing its checksum or does not match it. A missing or unknown
sub-command, a *clk_gate* with neither get nor set, a *set* with no state
and an unknown gate name each show the usage message and give 1 as well.

An Ethernet address which fails its checksum is reported but does not change
the return value.

See also
--------

* :doc:`sf<../sf>` for reading and writing the same flash by hand
* :doc:`saveenv<../saveenv>` for keeping the variables this command sets
* :doc:`clk<../clk>` for the clocks of a board which describes them in its
  devicetree, rather than through a register of its own
