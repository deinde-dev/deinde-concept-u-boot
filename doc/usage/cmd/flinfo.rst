.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: flinfo (command)

flinfo command
==============

Synopsis
--------

::

    flinfo
    flinfo bank

Description
-----------

The flinfo command shows what U-Boot knows about the parallel NOR flash it
found at start-up: for each bank its size, how many erase sectors it holds,
the address each of those sectors starts at, and whether the sector is
protected against being erased or programmed. A sector marked (RO) is
protected.

With no argument every bank is listed. With a bank number only that bank is
shown. Banks are numbered from 1, as the erase and protect commands number
them, and asking for a bank which does not exist is an error.

bank
    number of the bank to show, counting from 1, hexadecimal

The addresses are the ones the flash answers to, so they can be handed to
the md command to read the contents and to the cp command to program them.

Example
-------

This example is from sandbox, whose emulated bank holds its contents in
memory which U-Boot allocates at start-up, so the addresses differ from one
build to the next:

::

    => flinfo

    Bank # 1: sandbox NOR flash
      Size: 256 KB in 4 Sectors
      Sector Start Addresses:
        0659F000      065AF000      065BF000      065CF000

The second sector is then protected, which flinfo reports against that
sector alone:

::

    => protect on 1:1
    Protect Flash Sectors 1-1 in Bank # 1
    => flinfo 1

    Bank # 1: sandbox NOR flash
      Size: 256 KB in 4 Sectors
      Sector Start Addresses:
        0659F000      065AF000 (RO) 065BF000      065CF000

Configuration
-------------

The flinfo command is available if CONFIG_CMD_FLASH=y, which needs a
parallel NOR flash driver: CONFIG_FLASH_CFI_DRIVER=y for a CFI device, or
another back end under CONFIG_MTD_NOR_FLASH=y.

Return value
------------

The return value $? is 0 (true) if the information is shown. It is 1 (false)
if a bank number is given which the board does not have.

See also
--------

* :doc:`erase<erase>` for erasing the sectors this command lists
* :doc:`protect<protect>` for changing the protection it reports
* :doc:`cp<cp>` for programming flash at the addresses shown here
* :doc:`md<md>` for reading the contents of a sector
* :doc:`imls<imls>` for the images held at the sector boundaries this
  command lists
* :doc:`afs<afs>` for images held in the banks this command lists, in the
  layout the ARM Firmware Suite defines
* :doc:`mtd<mtd>` for flash reached through the MTD layer, which names
  devices and partitions rather than addresses
* :doc:`bdinfo<bdinfo>` for the flash start and size the board records
