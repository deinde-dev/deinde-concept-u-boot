.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: eeprom (command)

eeprom command
==============

Synopsis
--------

::

    eeprom list
    eeprom read <device_specifier> <addr> <off> <cnt>
    eeprom write <device_specifier> <addr> <off> <cnt>
    eeprom print [-l <layout_version>] <device_specifier>
    eeprom update [-l <layout_version>] <device_specifier> <field> <value>

Description
-----------

The eeprom command copies bytes between memory and an EEPROM chip on an I2C
bus. FRAM and other memory devices which answer like an EEPROM are handled the
same way.

The command works a byte offset at a time rather than through a filesystem, so
it is up to the caller to know what lives where in the chip.

eeprom list
~~~~~~~~~~~

This shows each EEPROM device known to driver model, with the name of its
driver in brackets. A partition of a device, declared in the devicetree,
appears as a device of its own.

eeprom read
~~~~~~~~~~~

This reads *cnt* bytes from offset *off* in the chip and writes them to memory
at *addr*.

eeprom write
~~~~~~~~~~~~

This writes *cnt* bytes from memory at *addr* to offset *off* in the chip. A
device which needs a delay between pages gets one, so writing a large region
takes a while.

eeprom print
~~~~~~~~~~~~

This shows the fields of the chip's layout and their values in a readable
form. It is available only with CONFIG_CMD_EEPROM_LAYOUT, which also needs the
board to describe its layout.

eeprom update
~~~~~~~~~~~~~

This sets one field of the layout to *value* and writes the whole layout back
to the chip. The value takes the same form as the one *eeprom print* shows.
This too needs CONFIG_CMD_EEPROM_LAYOUT.

device_specifier
    chip to work on, which can be left out, given as a device name as shown by
    *eeprom list*, or given as an I2C chip address in hex with the bus number
    in front of it. With nothing the first EEPROM device driver model knows
    about is used. With a chip address and no bus number the bus is left
    unset, which fails on a board using driver-model I2C

addr
    memory address, in hex

off
    offset within the chip, in hex

cnt
    number of bytes to transfer, in hex

layout_version
    layout to use in place of the one detected from the data in the chip. The
    names a board accepts are listed in the command's help, and the option
    exists only with CONFIG_EEPROM_LAYOUT_VERSIONS

Example
-------

This uses the EEPROM emulator of the sandbox devicetree, a 256-byte chip at
address 0x2c on bus 0. The emulator starts with a MAC address at offset 0x18
and zeros everywhere else::

    => eeprom list
    eeprom@2c (i2c_eeprom)
    bootcount@10 (i2c_eeprom_partition)
    => mw.b 1000 ab 10
    => eeprom write 1000 0 10

    EEPROM @0x0 write: addr 0x00001000  off 0x0000  count 16 ... done
    => eeprom read 2000 0 10

    EEPROM @0x0 read: addr 0x00002000  off 0x0000  count 16 ... done
    => md.b 2000 10
    00002000: ab ab ab ab ab ab ab ab ab ab ab ab ab ab ab ab  ................

The chip address shown in that message is 0 because driver model found the
device for itself and never needed one. Naming the device, or giving the bus
and the chip address, reads the same chip::

    => eeprom read eeprom@2c 3000 18 6

    EEPROM @0x0 read: addr 0x00003000  off 0x0018  count 6 ... done
    => md.b 3000 6
    00003000: 02 00 11 22 33 45                                ..."3E
    => eeprom read 0 2c 4000 0 4

    EEPROM @0x2C read: addr 0x00004000  off 0x0000  count 4 ... done
    => md.b 4000 4
    00004000: ab ab ab ab                                      ....

A chip address on its own leaves the bus unset, so the lookup fails::

    => eeprom read 2c 4000 0 4

    EEPROM @0x2C read: addr 0x00004000  off 0x0000  count 4 ... eeprom_rw_block: Cannot find udev for a bus -1
    done

Configuration
-------------

The command is only available if CONFIG_CMD_EEPROM=y. The *print* and *update*
sub-commands need CONFIG_CMD_EEPROM_LAYOUT=y as well, and their -l option
needs CONFIG_EEPROM_LAYOUT_VERSIONS=y.

The *list* sub-command, and the device specifier given as a name, need
CONFIG_I2C_EEPROM=y. Without it the chip is always named by its I2C address.

Return value
------------

The return value $? is 0 (true) if the transfer finished and 1 (false) if the
chip could not be found, if the transfer failed, or if the command line was
not understood.

See also
--------

* :doc:`i2c<i2c>` for reaching the same chip register by register, without
  the EEPROM uclass
* :doc:`mw<mw>` for filling memory before writing it to the chip
* :doc:`md<md>` for showing the data a read has brought in
* :doc:`bootcount<bootcount>` for a counter which a board may keep in a
  partition of its EEPROM
* :doc:`tlv_eeprom<tlv_eeprom>` for reading and writing the same sort of chip
  in the ONIE TlvInfo format
* :doc:`fru<xilinx/fru>` for decoding a read which has brought in an IPMI FRU
  information table
* :doc:`mac<mac>` for the board-identity EEPROM of an NXP, SiFive or StarFive
  board, which holds the MAC addresses U-Boot boots with
* :doc:`cfgblock<toradex/cfgblock>` for the Toradex config block, which a
  carrier board holds in such a chip
