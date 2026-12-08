.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: protect (command)

protect command
===============

Synopsis
--------

::

    protect on|off start end
    protect on|off start +len
    protect on|off N:SF[-SL]
    protect on|off bank N
    protect on|off part-id
    protect on|off all

Description
-----------

The protect command marks sectors of parallel NOR flash as protected, or
takes that mark off again. A protected sector is not erased by the
:doc:`erase<erase>` command, and a write to it through the
:doc:`cp<cp>` command is refused with 'Can't write to protected Flash
sectors'. This guards the sectors holding U-Boot itself, or any other part
of the flash which should not be rewritten by accident.

Protection is applied a whole sector at a time, so each form names one or
more complete sectors; the :doc:`flinfo<flinfo>` command lists the sectors
of each bank and shows which of them are protected.

on
    protect the sectors named

off
    make the sectors named writable again

start
    first address to act on, which must be the start of a sector,
    hexadecimal

end
    last address to act on, which must be the last address of a sector,
    hexadecimal

len
    number of bytes to act on, hexadecimal. The end of the range is rounded
    up to the end of the sector it falls in

N
    bank number, counting from 1, decimal

SF, SL
    first and last sector within bank *N*, counting from 0, decimal. The
    last sector defaults to the first, so a single sector needs no range

part-id
    name of an MTD partition, as *mtdparts* defines it. This form is
    available if CONFIG_CMD_MTDPARTS=y

all
    act on every sector of every bank

Where the board sets CONFIG_SYS_FLASH_PROTECTION=y the command asks the
device to protect the sectors, and reports a dot for each one as it goes.
Otherwise the protection is kept by U-Boot alone, which is enough to stop
its own commands writing to the sectors but is forgotten when the board
resets.

Example
-------

This example is from sandbox, which emulates one bank of four 64KB
sectors. Protecting the first sector stops it being written:

::

    => protect on 1:0
    Protect Flash Sectors 0-0 in Bank # 1
    => cp 1000 659F000 1
    Copy to Flash... Can't write to protected Flash sectors
    => protect off 1:0
    Un-Protect Flash Sectors 0-0 in Bank # 1

An address range covers whole sectors, and the command says how many it
acted on:

::

    => protect on 659F000 65BEFFF
    Protected 2 sectors
    => protect off all
    Un-Protect Flash Bank # 1

Configuration
-------------

The protect command is available if CONFIG_CMD_FLASH=y, which needs a
parallel NOR flash driver: CONFIG_FLASH_CFI_DRIVER=y for a CFI device, or
another back end under CONFIG_MTD_NOR_FLASH=y.

Return value
------------

The return value $? is 0 (true) if the protection is changed. It is 1
(false) if the bank or sector does not exist, if an address is not a
number, if the range does not start and end on a sector boundary, or if the
device refuses to change the protection.

See also
--------

* :doc:`flinfo<flinfo>` for which sectors are protected
* :doc:`erase<erase>` for erasing the sectors which are not
* :doc:`cp<cp>` for programming flash, which protection refuses
* :doc:`mtd<mtd>` for flash reached through the MTD layer, which has no
  protection of this kind
