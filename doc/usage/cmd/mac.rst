.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mac (command)

mac command
===========

Synopsis
--------

::

    mac
    mac <sub-command> [<value>]

Description
-----------

The mac command reads and writes the board-identity EEPROM, which holds the
serial number, the board revision and the MAC addresses of the on-board
Ethernet ports. U-Boot reads that EEPROM at start-up and sets 'ethaddr' and
its numbered siblings from it, so the command is how a factory, or anyone
replacing a board's EEPROM, puts those addresses there in the first place.

Three boards define a command of this name, with EEPROM layouts and
sub-commands of their own. All three keep a copy of the EEPROM in memory:
the sub-commands change that copy, and only the save sub-command writes it
back, so a mistake is harmless until then. With no argument the command
shows the copy.

NXP QorIQ and Layerscape
~~~~~~~~~~~~~~~~~~~~~~~~

These boards use the NXID format described in application note AN3638,
which holds up to sixteen MAC addresses. The older CCID format, with eight,
is also understood.

::

    mac read
    mac save
    mac id
    mac num <string>
    mac errata <string>
    mac date <YYMMDDhhmmss>
    mac ports <n>
    mac <x> <xx:xx:xx:xx:xx:xx>

read
    read the EEPROM into the memory copy

save
    write the memory copy back to the EEPROM, updating its CRC

id
    set the tag of the memory copy to NXID, or to CCID on a board using that
    format. This is how a blank EEPROM is started off

num <string>
    set the serial number

errata <string>
    set the errata level

date <YYMMDDhhmmss>
    set the build date, as twelve digits in BCD

ports <n>
    set the number of MAC addresses the EEPROM holds, in hex

<x> <xx:xx:xx:xx:xx:xx>
    set the MAC address of port x, counting from zero, as a colon-separated
    string. The port number is given in decimal

Apart from *read* and *id*, every sub-command needs a tag which has already
been recognised, and says so if there is none.

SiFive HiFive Unmatched
~~~~~~~~~~~~~~~~~~~~~~~

::

    mac read_eeprom
    mac write_eeprom
    mac initialize
    mac manuf_test_status <unknown|pass|fail>
    mac mac_address <xx:xx:xx:xx:xx:xx>
    mac product_id <id>
    mac pcb_revision <rev>
    mac bom_variant <var>
    mac bom_revision <rev>

This EEPROM holds one MAC address, a product ID, the PCB and BOM revisions
and a manufacturing test result. *initialize* fills the memory copy with the
magic bytes and defaults, *read_eeprom* reads the device and *write_eeprom*
writes it back.

StarFive VisionFive 2
~~~~~~~~~~~~~~~~~~~~~

::

    mac read_eeprom
    mac write_eeprom
    mac initialize
    mac raw
    mac vendor <name>
    mac product_id <id>
    mac mac0_address <xx:xx:xx:xx:xx:xx>
    mac mac1_address <xx:xx:xx:xx:xx:xx>
    mac pcb_revision <rev>
    mac bom_revision <rev>
    mac onboard_module <flags>

This EEPROM follows the Raspberry Pi HAT layout and holds two MAC addresses,
one per Ethernet port, as well as a vendor string, a product serial number
and a flag for the on-board WIFI and Bluetooth module. *raw* shows the
memory copy as a hex dump. Nothing is shown by the bare command until the
EEPROM has been read. The four sub-commands which take no value show the
usage message if an argument is given after them, unless
CONFIG_CMD_ARG_CHECK is disabled, in which case it is ignored.

*mac0_address*, *mac1_address*, *pcb_revision* and *bom_revision* check the
value they are given. One they refuse leaves the memory copy as it is and
the command reports a failure.

Every sub-command which takes a value needs the magic number in the memory
copy, which *read_eeprom* and *initialize* put there, and reports a failure
if it is missing.

Example
-------

Only the VisionFive 2 is in the lab, so the examples for the other two
boards are worked out from the code rather than captured.

On an NXP Layerscape board the bare command shows the memory copy, ending
with the CRC the EEPROM carries::

    => mac
    ID: NXID v1
    SN: LS1046AQDS0001
    Errata: A
    Build date: 2019/03/12 02:22:05 PM
    Eth0: 00:04:9f:05:4e:60
    Eth1: 00:04:9f:05:4e:61
    CRC: 0d3ab5ec

Setting the address of the second port and writing the EEPROM back::

    => mac 1 00:04:9f:05:4e:65
    => mac save
    Programming passed.

On the HiFive Unmatched the same command shows that board's fields::

    => mac
    SiFive PCB EEPROM format v1
    Product ID: 0002 (HiFive Unmatched)
    PCB revision: 3
    BOM revision: B
    BOM variant: 0
    Serial number: SF105SZ212500174
    Ethernet MAC address: 70:b3:d5:92:f0:01
    CRC: 8d0a4c04

On the VisionFive 2 the listing has a banner above and below it, with a blank
line outside each. This is captured from the vf2 board in the lab, where
test/py/tests/test_starfive_mac.py runs the command; the serial number, the
revisions and the two MAC addresses are this board's own::

    => mac

    --------EEPROM INFO--------
    Vendor : StarFive Technology Co., Ltd.
    Product full SN: VF7110B1-2317-D008E000-17007766
    data version: 0x2
    PCB revision: 0xb2
    BOM revision: A
    Ethernet MAC0 address: 6c:cf:39:00:81:fa
    Ethernet MAC1 address: 6c:cf:39:00:81:fb
    --------EEPROM INFO--------

The data version is the version of the custom atom and says which fields
follow it. Versions 2 and 3 are understood, version 3 adding the on-board
module flag; any other version is reported and the copy shown as a hex dump.

The *raw* sub-command shows that copy whatever the version is, all 136 bytes
of it, starting with the 'SFVF' signature which marks the header::

    => mac raw
    00: 53 46 56 46 02 00 02 00 88 00 00 00 01 00 01 00
    10: 58 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
    20: 00 00 00 00 00 00 00 00 20 20 53 74 61 72 46 69
    30: 76 65 20 54 65 63 68 6E 6F 6C 6F 67 79 20 43 6F
    40: 2E 2C 20 4C 74 64 2E 00 00 00 56 46 37 31 31 30
    50: 42 31 2D 32 33 31 37 2D 44 30 30 38 45 30 30 30
    60: 2D 31 37 30 30 37 37 36 36 00 7C 54 04 00 02 00
    70: 14 00 00 00 02 00 B2 41 6C CF 39 00 81 FA 6C CF
    80: 39 00 81 FB 00 00 B0 94

Configuration
-------------

On the NXP boards the command is only available if CONFIG_ID_EEPROM=y and
one of CONFIG_SYS_I2C_EEPROM_NXID and CONFIG_SYS_I2C_EEPROM_CCID is set. On
the other two it comes with the board, so no option turns it off.

Return value
------------

The return value $? is set to 0 (true) in nearly every case, including the
ones where the command reports that it cannot do what was asked. It is set
to 1 (false) where a sub-command is not recognised, where a value is missing,
and, on the VisionFive 2, where reading or writing the EEPROM fails, where
a value is refused and where the memory copy holds no magic number.

On the VisionFive 2 a failed read reports::

    Reading the EEPROM failed.

A sub-command taking a value reports this where the memory copy has not
been read, since it has nothing to change::

    Please read the EEPROM ('read_eeprom') and/or initialize the EEPROM ('initialize') first.

A refused value is reported by the sub-command which checks it::

    The MAC address doesn't match StarFive OUI 6C:CF:39:
    PCB revision must not be greater than 255
    BOM revision must be an uppercase letter between A and Z

See also
--------

* :doc:`eeprom<eeprom>` for reading and writing an EEPROM by address, without
  knowing what is in it
* :doc:`tlv_eeprom<tlv_eeprom>` for the ONIE TLV format, which other boards
  use for the same purpose
* :doc:`sysid<socfpga/sysid>` for board identity held in an FPGA register
  rather than an EEPROM
* :doc:`net<net>` for the Ethernet interfaces whose addresses this command
  programs
