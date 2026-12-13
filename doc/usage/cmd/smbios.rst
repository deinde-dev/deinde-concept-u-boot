.. SPDX-License-Identifier: GPL-2.0-or-later

.. index::
   single: smbios (command)

smbios command
==============

Synopsis
--------

::

    smbios

Description
-----------

The smbios command displays the SMBIOS (System Management BIOS) tables, which
describe the hardware and the firmware to the operating system. See also
:doc:`../smbios`.

The command takes no arguments and no options. It shows the version from the
entry point, the number of structures and the address of the table, then walks
the structures in order, giving the handle, the DMI type, the length and the
address of each.

Structures of a type the command knows about are decoded field by field:
types 0 (BIOS), 1 (system), 2 (baseboard), 3 (chassis), 4 (processor),
7 (cache), 9 (system slots), 16 (physical memory array), 17 (memory device),
19 (memory array mapped address) and 127 (end of table). Any other type is
shown as a hex dump of its header and data, followed by its strings.

Example
-------

This is a sandbox build, with the output of a few structures left out::

    => smbios
    SMBIOS 3.7.0 present.
    11 structures occupying 754 bytes
    Table at 669b020

    Handle 0x0000, DMI type 0, 26 bytes at 669b020
    BIOS Information
        Vendor: Deinde Concept U-Boot
        BIOS Version: 2026.12-rc3-gffa1786afa7d
        BIOS Release Date: 12/01/2026
        BIOS ROM Size: 0x00
        BIOS Characteristics: 0x0000000000010880
        BIOS Characteristics Extension Byte 1: 0x01
        BIOS Characteristics Extension Byte 2: 0x0c
        System BIOS Major Release: 0x1a
        System BIOS Minor Release: 0x0c
        Embedded Controller Firmware Major Release: 0xff
        Embedded Controller Firmware Minor Release: 0xff
        Extended BIOS ROM Size: 0x0000

    Handle 0x0001, DMI type 1, 27 bytes at 669b076
    System Information
        Manufacturer: Sandbox Corp
        Product Name: Sandbox Computer
        Version: 1.0
        Serial Number: SB12345678
        UUID: 00000000-0000-0000-0000-000000000000
        Wake-up Type: Unknown
        SKU Number: SANDBOX-SKU
        Family: Sandbox_Family

    ...

    Handle 0x0009, DMI type 32, 11 bytes at 669b2ff
    Header and Data:
        00000000: 20 0b 09 00 00 00 00 00 00 00 00

    Handle 0x000a, DMI type 127, 4 bytes at 669b30c
    End Of Table

Configuration
-------------

The command is only available if CONFIG_CMD_SMBIOS=y. The hex dump shown for
an unknown structure type needs CONFIG_HEXDUMP=y; without it only the strings
of such a structure are shown.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. If no SMBIOS
table is present, the anchor format is not recognised or the anchor checksum
is wrong, the return value $? is set to 1 (false).

See also
--------

* :doc:`chid<chid>` for the hardware IDs which are calculated from a few of
  the values in these tables
* :doc:`efi<efi>` for the configuration tables of the EFI firmware which
  started U-Boot, one of which points to its own SMBIOS tables
