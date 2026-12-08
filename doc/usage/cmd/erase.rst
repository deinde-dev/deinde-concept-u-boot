.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: erase (command)

erase command
=============

Synopsis
--------

::

    erase start end
    erase start +len
    erase N:SF[-SL]
    erase bank N
    erase part-id
    erase all

Description
-----------

The erase command erases parallel NOR flash, which sets every bit of the
erased sectors, so that the cp command can then program them. Flash can
only be erased a whole sector at a time, so each form names one or more
complete sectors; the :doc:`flinfo<flinfo>` command lists the sectors of
each bank and the address each one starts at.

A protected sector is not erased. The command says how many such sectors it
left alone and carries on with the rest.

start
    first address to erase, which must be the start of a sector,
    hexadecimal

end
    last address to erase, which must be the last address of a sector,
    hexadecimal

len
    number of bytes to erase, hexadecimal. The end of the range is rounded
    up to the end of the sector it falls in, so a length which stops
    part-way through a sector still erases the whole of it

N
    bank number, counting from 1, decimal

SF, SL
    first and last sector to erase within bank *N*, counting from 0,
    decimal. The last sector defaults to the first, so a single sector
    needs no range

part-id
    name of an MTD partition, as *mtdparts* defines it. This form is
    available if CONFIG_CMD_MTDPARTS=y

all
    erase every bank

Example
-------

This example is from sandbox, which emulates one bank of four 64KB
sectors. First the whole bank, then two of its sectors, then the same two
sectors by address:

::

    => erase all
    Erase Flash Bank # 1
    .... done
    => erase 1:1-2
    Erase Flash Sectors 1-2 in Bank # 1
    .. done
    => erase 65AF000 65CEFFF

    .. done
    Erased 2 sectors

A length works out the same way, since the end of the range is rounded up
to a sector boundary:

::

    => erase 65AF000 +20000

    .. done
    Erased 2 sectors

A protected sector is reported and skipped:

::

    => protect on 1:0
    Protect Flash Sectors 0-0 in Bank # 1
    => erase all
    Erase Flash Bank # 1 - Warning: 1 protected sectors will not be erased!
    ... done

Configuration
-------------

The erase command is available if CONFIG_CMD_FLASH=y, which needs a
parallel NOR flash driver: CONFIG_FLASH_CFI_DRIVER=y for a CFI device, or
another back end under CONFIG_MTD_NOR_FLASH=y.

Return value
------------

The return value $? is 0 (true) if the sectors are erased. It is 1 (false)
if the bank or sector does not exist, if an address is not a number, if the
range does not start and end on a sector boundary, or if the device reports
a failure.

See also
--------

* :doc:`flinfo<flinfo>` for the sectors of each bank and their addresses
* :doc:`protect<protect>` for keeping a sector from being erased
* :doc:`cp<cp>` for programming the sectors once they are erased
* :doc:`mtd<mtd>` for erasing flash through the MTD layer, which names
  devices and partitions rather than addresses
* :doc:`mtdparts<mtdparts>` for the partition names this command accepts
