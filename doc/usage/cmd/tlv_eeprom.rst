.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: tlv_eeprom (command)

tlv_eeprom command
==================

Synopsis
--------

::

    tlv_eeprom
    tlv_eeprom dev [<devnum>]
    tlv_eeprom read
    tlv_eeprom write
    tlv_eeprom set <type_code> [<string_value>]
    tlv_eeprom erase
    tlv_eeprom list

Description
-----------

The tlv_eeprom command reads and writes a board-information EEPROM holding
data in the ONIE TlvInfo format, a sequence of type-length-value fields
carrying the product name, serial number, base MAC address and the like. The
format is described at
https://opencomputeproject.github.io/onie/design-spec/hw_requirements.html

The command keeps a copy of the EEPROM contents in memory. Everything but
'read' and 'write' works on that copy, so a field can be set and checked
before anything reaches the chip. The contents are read on first use and
written back only by 'write'.

If the chip does not hold a valid TlvInfo block, or its CRC-32 does not match,
the in-memory copy starts as an empty block instead, which is how a blank
EEPROM is programmed for the first time.

With no sub-command the contents are shown, reading them from the chip first
if that has not happened yet.

dev
    with no device number, list the EEPROM devices, marking the current one
    with '(\*)'. The list is empty until the contents have been read, since
    that is what finds the devices. With a device number, make that device
    the current one and forget the in-memory copy, so that the next command
    reads from the new device

read
    load the contents from the current device into memory, replacing what is
    there

write
    update the CRC-32 field and write the in-memory copy to the current
    device. This is the only sub-command which changes the chip

set
    set a field to a value, replacing the field if it is already present. With
    no value the field is deleted. The value is interpreted according to the
    type code: a string for the text fields, a number for the device version
    and the MAC-address count, 'MM/DD/YYYY hh:mm:ss' for the manufacture
    date, 'XX:XX:XX:XX:XX:XX' for the base MAC address, and a list of
    separated byte values for anything else. The CRC-32 field cannot be set,
    since the command maintains it

erase
    replace the in-memory copy with an empty TlvInfo block. The chip is left
    alone until 'write' is used

list
    show the type codes the command understands, with their names

Only the first letter of the sub-command is looked at, so 'tlv_eeprom reset'
does the same as 'tlv_eeprom read'.

Every sub-command but 'read' and 'dev' requires that the contents have been
read, either by 'tlv_eeprom' on its own or by 'tlv_eeprom read'; otherwise the
command says so and does nothing.

Example
-------

This shows programming a blank EEPROM on sandbox, whose emulated chip holds no
TlvInfo block, so the in-memory copy starts empty::

    => tlv_eeprom read
    EEPROM data loaded from device to memory.
    => tlv_eeprom dev
    TLV: 0 (*)
    TLV: 1
    => tlv_eeprom set 0x21 Sandbox
    => tlv_eeprom set 0x23 1234567890
    => tlv_eeprom set 0x24 02:00:11:22:33:44
    => tlv_eeprom set 0x25 '12/04/2026 12:00:00'
    => tlv_eeprom
    TLV: 0
    TlvInfo Header:
       Id String:    TlvInfo
       Version:      1
       Total Length: 56
    TLV Name             Code Len Value
    -------------------- ---- --- -----
    Product Name         0x21   7 Sandbox
    Serial Number        0x23  10 1234567890
    Base MAC Address     0x24   6 02:00:11:22:33:44
    Manufacture Date     0x25  19 12/04/2026 12:00:00
    CRC-32               0xFE   4 0x08C4A9B5
    Checksum is valid.
    => tlv_eeprom write
    Programming passed.

The type codes and their names::

    => tlv_eeprom list
    TLV Code    TLV Name
    ========    =================
    0x21        Product Name
    0x22        Part Number
    0x23        Serial Number
    0x24        Base MAC Address
    0x25        Manufacture Date
    0x26        Device Version
    0x27        Label Revision
    0x28        Platform Name
    0x29        ONIE Version
    0x2A        MAC Addresses
    0x2B        Manufacturer
    0x2C        Country Code
    0x2D        Vendor Name
    0x2E        Diag Version
    0x2F        Service Tag
    0xFD        Vendor Extension
    0xFE        CRC-32

Dropping a field and putting the in-memory copy back as it is on the chip::

    => tlv_eeprom set 0x23
    => tlv_eeprom erase
    EEPROM data in memory reset.
    => tlv_eeprom read
    EEPROM data loaded from device to memory.

Configuration
-------------

The command is only available if CONFIG_CMD_TLV_EEPROM=y, which needs
CONFIG_I2C_EEPROM=y. CONFIG_SPL_CMD_TLV_EEPROM=y builds the reading side for
SPL, where a board reads its MAC address and serial number before U-Boot
proper starts.

Return value
------------

The return value $? is 0 (true) for every sub-command, whether or not it did
what was asked: a device which cannot be read, a value which is not valid for
its type code and an attempt to set the CRC-32 field all report the problem in
the output and still give 0. It is 1 (false) only when no sub-command matches,
or when 'set' is given more than two arguments, in which case the usage text
is shown.

See also
--------

* :doc:`i2c<i2c>` for reaching the same chip byte by byte, which is the way to
  look at an EEPROM holding something other than TlvInfo data
* :doc:`bootcount<bootcount>` for another user of a board EEPROM, which on
  some boards shares the chip
* :doc:`eeprom<eeprom>` for reading and writing an EEPROM as plain bytes
* :doc:`fru<xilinx/fru>` for the same sort of board information in the IPMI
  FRU format, which AMD and Xilinx boards use
* :doc:`mac<mac>` for the same sort of board information in the older
  Freescale format
