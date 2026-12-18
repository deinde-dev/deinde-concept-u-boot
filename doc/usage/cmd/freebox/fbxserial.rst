.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fbxserial (command)

fbxserial command
=================

Synopsis
--------

::

    fbxserial show [dev] [offset]
    fbxserial init [dev] [offset]

Description
-----------

The fbxserial command reads the Freebox serial-info structure which the
Nodebox 10G keeps in its eMMC and either prints it or uses the MAC address
in it to set the board's Ethernet addresses. The structure holds the board
type, its hardware version, who made it and when, its serial number, a base
MAC address and, where the board came as part of a bundle, the bundle's own
serial number.

*dev* is the MMC device number, read as decimal, and defaults to 0.
*offset* is the byte offset of the structure within that device, read as
hex, and defaults to CONFIG_NBX_MMC_PART_SERIAL_OFFSET. Giving the offset
only makes sense alongside the device, since the arguments are positional.
The command switches the device to hardware partition 0, the user data area,
before reading.

show
    print the serial info. This is what *fbxserial* on its own does, using
    the default device and offset; the sub-command name has to be there for
    an argument to be accepted, so *fbxserial 1* shows the usage message
    rather than reading device 1

init
    set *ethaddr*, *eth1addr* and *eth2addr* to the base MAC address, and
    print the serial info as *show* does. The board does this for itself
    during start-up, from an EVT_SETTINGS_R event spy, so the command is for
    repeating it by hand after the eMMC has been programmed

The structure is checked before it is used: its magic must match, its
version must be no newer than the one this code understands, its length must
be within the structure which has been read, and its CRC32 must agree. A
structure which fails any of those checks is replaced by a set of defaults
naming board type 9018 with the Freebox OUI and a MAC address ending in
00:00:fd, and *show* says so before printing them. Both sub-commands print
the defaults in that case rather than nothing, and *init* sets the Ethernet
addresses from them, so a board whose eMMC has never been programmed still
has usable variables.

The on-disk structure is big-endian, whatever the board is.

Example
-------

A board with its serial info programmed::

    => fbxserial show
    Serial: 9018-03-F-(26)07-01-00417 / 00000001
    Mac:    00:07:CB:12:34:56
    Bundle: 1942-01-F-(25)44-02-00133

    =>

The fields of the serial line are the board type, the hardware version and
the manufacturer as a single letter, then the production date, then a
two-digit batch number, then the serial number, and finally the feature
flags in hex. The date comes from a single field holding the year and the
week as one decimal number — 2607 for week 7 of 2026 — which the command
prints as the year in brackets followed by the week. A manufacturer code
which is not printable is shown as a question mark, and a board which is not
part of a bundle has no *Bundle* line.

Reading the structure from somewhere it is not gives the defaults::

    => fbxserial show 0 900000
    Invalid magic for serial info (ffffffff != 2d9521ab)!
    Warning: Using default serial info
    Serial: 9018-00-_-(00)00-00-00000 / 00000000
    Mac:    00:07:CB:00:00:FD

    =>

Setting the Ethernet addresses reports what it found and leaves the three
variables behind::

    => fbxserial init
    Serial: 9018-03-F-(26)07-01-00417 / 00000001
    Mac:    00:07:CB:12:34:56
    Bundle: 1942-01-F-(25)44-02-00133

    => printenv ethaddr eth1addr eth2addr
    ethaddr=00:07:cb:12:34:56
    eth1addr=00:07:cb:12:34:56
    eth2addr=00:07:cb:12:34:56

An MMC device which is not there is reported before anything is read::

    => fbxserial show 3
    No MMC device 3 found
    Warning: Using default serial info
    Serial: 9018-00-_-(00)00-00-00000 / 00000000
    Mac:    00:07:CB:00:00:FD

    =>

The output above is worked out from the code rather than captured: the
Nodebox 10G is not a board this documentation can be built and run on.

Configuration
-------------

The command is only available if CONFIG_CMD_NBX_FBXSERIAL=y, which needs
CONFIG_MMC_SDHCI_XENON and is set in mvebu_nbx_88f8040_defconfig.
CONFIG_NBX_MMC_PART_SERIAL_OFFSET gives the default offset, 0x800000.

Return value
------------

The return value $? is 0 (true) for *show* whatever happens, since printing
the defaults counts as having printed something; the warning line is the
only sign that the eMMC was not read. For *init* it is 0 (true) when the
structure was read and validated and 1 (false) otherwise, even though the
Ethernet addresses are set either way. An unknown sub-command shows the
usage message and returns 1 (false).

See also
--------

* :doc:`emmcboot<emmcboot>` for the boot images kept in the same eMMC
* :doc:`mmc<../mmc>` for reading or writing the same eMMC device by hand,
  which is how the serial info is programmed
* :doc:`env<../env>` for the Ethernet address variables *init* sets
