.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cfgblock (command)

cfgblock command
================

Synopsis
--------

::

    cfgblock create [-y] [<barcode>]
    cfgblock create carrier [-y] [<barcode>]
    cfgblock reload

Description
-----------

The cfgblock command handles the Toradex config block, a 32-byte record which
every Toradex module carries in its on-module storage. The block holds the
module's product ID, its hardware version and its serial number, from which
U-Boot derives the Ethernet MAC address and the module name it reports at
start-up. It is written on the production line and the command is there for
that, and for a module whose block has been erased along with the rest of its
storage.

The record is a sequence of tags, each four bytes of header followed by its
value. A valid block starts with a validity tag; the hardware tag then gives
the product ID, the major and minor version and the assembly revision, and
the MAC tag gives the six bytes of the address, the serial number being the
low 24 bits of it with the Toradex OUI stripped off.

Where the block lives depends on the module. Most keep it in the first boot
partition of the on-module eMMC, at the offset
CONFIG_TDX_CFG_BLOCK_OFFSET, which is counted back from the end of the
partition when it is negative; others keep it in NAND, in NOR flash or in an
I2C EEPROM. The command reads and writes whichever of those the module is
configured for, so the same sub-commands work everywhere.

cfgblock create
~~~~~~~~~~~~~~~

This writes a new block for the module itself. The current block is read
first, and what happens when a valid one is found depends on the storage: on
NAND and NOR the command fails, naming the erase block or the sector which
has to be erased by hand first, while on eMMC and EEPROM it asks before
overwriting unless *-y* is given.

The module data then comes either from a barcode given on the command line or
from four questions asked at the console. Finally the block is assembled and
written, and the command reports what it did.

-y
    overwrite an existing block without asking

barcode
    the sixteen digits of the module's barcode label: four for the product
    ID, one each for the major and minor version, two for the assembly
    revision and eight for the serial number

cfgblock create carrier
~~~~~~~~~~~~~~~~~~~~~~~

This writes the config block of the carrier board instead, in the carrier's
own EEPROM, and is built only on the modules which have
CONFIG_TDX_CFG_BLOCK_EXTRA. The block has the same shape, with a serial tag
in place of the MAC tag, since the carrier has no Ethernet address of its
own. Asked interactively, the command lists the carrier boards it knows and
the ID of each.

The carrier block always lives in an EEPROM, so a valid one is never refused
as it is on NAND and NOR: the command asks before overwriting it, unless *-y*
is given, and *-y* then comes before the barcode as it does above. A write
which the EEPROM refuses is reported as *Failed to write Toradex Extra config
block* with the error number, the module's own block being untouched.

cfgblock reload
~~~~~~~~~~~~~~~

This reads the block from storage again and parses it into U-Boot's own copy,
which is otherwise read once as the board starts up. It is what to run after
writing a block, or after the storage has been changed by other means.
Nothing is reported when the block is read.

The sub-command takes no arguments of its own, and anything after it shows
the usage message where CONFIG_CMD_ARG_CHECK is enabled.

Example
-------

The first example and the last are captured from the colibrimx8 board in the
lab, where test/py/tests/test_cfgblock.py runs the command on a Colibri
iMX8X. The rest are derived from the code, since each of those writes the
module's identity, which no test may do.

Reloading a block which is there says nothing at all::

    => cfgblock reload
    =>

Creating one from a barcode, on a module whose eMMC already holds a valid
block::

    => cfgblock create 0038110010849223
    A valid Toradex config block is present, still recreate? [y/N] y
    Toradex config block successfully written
    =>

The same without being asked::

    => cfgblock create -y 0038110010849223
    Toradex config block successfully written
    =>

With no barcode the command asks for the same four values. The version is
entered as it appears on the label, the V being supplied by the prompt::

    => cfgblock create -y
    Enter the module PID4: 0038
    Enter the module version (e.g. V1.1B or V1.1#26): V1.1A
    Enter module serial number: 10849223
    Toradex config block successfully written
    =>

A barcode shorter than sixteen digits is refused::

    => cfgblock create -y 0038110A
    Argument too short, barcode is 16 chars long
    =>

A sub-command the command does not know shows the usage message, as do the
command on its own, an argument after *reload* and *-y* before *create*
rather than after it::

    => cfgblock show
    cfgblock - Toradex config block handling commands

    Usage:
    cfgblock create [-y] [barcode] - (Re-)create Toradex config block
    cfgblock create carrier [-y] [barcode] - (Re-)create Toradex Carrier config block
    cfgblock reload - Reload Toradex config block from flash
    =>

Configuration
-------------

The command is available when CONFIG_TDX_CFG_BLOCK=y, which every Toradex
module sets, and the *create carrier* sub-command when
CONFIG_TDX_CFG_BLOCK_EXTRA=y as well. The storage is chosen by
CONFIG_TDX_CFG_BLOCK_IS_IN_MMC, _IS_IN_NAND, _IS_IN_NOR or _IS_IN_EEPROM,
one of which each module selects, and its position by
CONFIG_TDX_CFG_BLOCK_OFFSET, plus CONFIG_TDX_CFG_BLOCK_DEV and
CONFIG_TDX_CFG_BLOCK_PART for the eMMC case.

CONFIG_CMD_ARG_CHECK, on by default, builds the check which refuses an
argument after *reload*; without it that argument is ignored.
CONFIG_CMD_ERR_MSG, also on by default, builds the error messages below.
Without it the command prints its name and the error number in their place.

Return value
------------

The return value $? is 0 (true) when a block is written or reloaded. It is
also 0 when a valid block is present and the question is answered with
anything but *y*, since nothing was then asked for.

It is 1 (false) when NAND or NOR already holds a valid block, which the
command refuses to replace, when the barcode is too short, when the module
version cannot be parsed, when there is not enough memory for the 32-byte
buffer, and when the storage refuses the write, which the command reports as
*Failed to write Toradex config block*, or *Failed to write Toradex Extra
config block* for the carrier, with the error number. A reload which finds no
valid block reports *Failed to reload Toradex config block: -22* and is 1 as
well.

A sub-command other than *create* or *reload* shows the usage message, and so
is 1, as do the command on its own and an argument after *reload*.

See also
--------

* :doc:`mmc<../mmc>` for the device most modules keep the block in, and for
  reaching its boot partitions
* :doc:`eeprom<../eeprom>` for the chip the carrier block always lives in
* :doc:`mfgr_fuse<mfgr_fuse>` for the boot-configuration fuses which the
  production line programs alongside this block, and
  :doc:`updt_fuse<updt_fuse>` for the fast-boot bit within them
* :doc:`pf0100_otp_prog<pf0100_otp_prog>` for the power-management chip's
  fuses, which the same line programs
* :doc:`select_dt_from_module_version<select_dt_from_module_version>` for the
  Apalis iMX8 revision, which comes from pins rather than from this block
* :doc:`The Toradex boards<../../../board/toradex/index>` for the modules
  which carry this command
