.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fwu_mdata_read (command)

fwu_mdata_read command
======================

Synopsis
--------

::

    fwu_mdata_read

Description
-----------

The fwu_mdata_read command is used to read the FWU metadata
structure. The command prints out information about the current active
bank, the previous active bank, image GUIDs, image acceptance etc.

The metadata is read in when the FWU subsystem starts up, so the command
shows the structure held in memory rather than reading the storage device
again.

The number of image entries shown, and the number of image GUIDs within
each, are fixed at build time by CONFIG_FWU_NUM_IMAGES_PER_BANK and
CONFIG_FWU_NUM_BANKS.

With version 2 of the metadata the command also shows the state of each of
the four banks the structure can describe, and dumps any custom fields which
follow the image entries and are covered by the CRC.

The command takes no arguments and no options.

Example
-------

This shows the metadata which test/dm/fwu_mdata.c writes to sandbox's mmc
device, with two banks and two images per bank::

    => fwu_mdata_read
            FWU Metadata
    crc32: 0x433fd54e
    version: 0x1
    size: 0xb0
    active_index: 0x0
    previous_active_index: 0x1
            Image Info

    Image Type Guid: 09D7CF52-0720-4710-91D1-08469B7FE9C8
    Location Guid: 49272BEB-8DD8-46DF-8D75-356C65EFF417
    Image Guid:  10057A86-DAF1-4F93-BA7F-B195F7FA4170
    Image Acceptance: yes
    Image Guid:  DB62ED3E-6237-4FB4-80C4-1B74D846A8E7
    Image Acceptance: yes

    Image Type Guid: 5A7021F5-FEF2-48B4-AABA-832E777418C0
    Location Guid: 49272BEB-8DD8-46DF-8D75-356C65EFF417
    Image Guid:  0BD20E3B-AB9F-4986-B790-8DF39C9CA382
    Image Acceptance: yes
    Image Guid:  0E25E46D-B615-4CD3-94DA-51798FB19EB1
    Image Acceptance: yes

Configuration
-------------

To use the fwu_mdata_read command, CONFIG_CMD_FWU_METADATA needs to be
enabled.

Return value
------------

The return value $? is always 0 (true). The command prints whatever the FWU
subsystem holds and has no failure path of its own. Passing an argument or
an option shows the usage message instead, with a return value of 1 (false).

See also
--------

* :doc:`efidebug<efidebug>` whose capsule sub-commands apply the firmware
  updates this metadata keeps track of
* :doc:`gpt<gpt>` for writing the partition table in which the metadata is
  found, by partition type GUID
* :doc:`part<part>` for listing those partitions and the type GUID of each
