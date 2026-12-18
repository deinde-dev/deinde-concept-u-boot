.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: boot_bank (command)

boot_bank command
=================

Synopsis
--------

::

    boot_bank <bank>        # LS1021A-TWR: 0 (upper) or 1 (lower)
    boot_bank <bank>        # LS1012A-RDB: 1 (lower) or 2 (upper)

Description
-----------

The boot_bank command points the board at the other copy of its firmware.
Both the LS1021A-TWR and the LS1012A-RDB carry two banks of flash, so that a
new U-Boot can be written into the bank the board is not running from and
tried without risking the one which is known to work.

The two boards are different commands which happen to share a name, and they
number their banks differently, so read the board's own line above before
using it.

LS1021A-TWR
~~~~~~~~~~~

The board's CPLD chooses the bank. The command sets the CPLD's
soft_mux_on register so that its registers override the physical switches,
writes the bank number into vbank, and then asks the CPLD to reset the
board, which comes back up reading its Reset Configuration Word and its
firmware from that bank.

0
    the upper bank

1
    the lower bank

The command does not return: the reset happens while it is still printing.

LS1012A-RDB
~~~~~~~~~~~

There is no CPLD on this board. The command writes to one of the
PCAL9555A I2C expanders on I2C bus 0, at address 0x24, which drives the
CFG_MUX_QSPI_S[1:0] pins of the QSPI chip-select demultiplexer:

1
    CFG_MUX_QSPI_S[1:0] = 0b00, the chip select routed to SPI memory bank 1,
    the lower bank, which is the power-on default

2
    CFG_MUX_QSPI_S[1:0] = 0b01, the chip select routed to SPI memory bank 2,
    the upper bank

The mux moves as soon as the expander is written, and the board is not
reset, so the next access to the QSPI flash — and the next boot — uses the
new bank. Note the command writes port 1 of the expander as a whole, so the
other pins of that port take the values the board expects as well.

Example
-------

On the LS1021A-TWR, switching to the lower bank. The board resets, so the
console goes on with the firmware in that bank starting up::

    => boot_bank 1
    Now switch to boot from flash bank 1.
    Reset board to enable configuration.

On the LS1012A-RDB the command is silent and the board keeps running::

    => boot_bank 2
    =>

A bank which is not one of the board's two is reported as a usage error.
On the LS1012A-RDB::

    => boot_bank 3
    boot_bank - Flash bank Selection Control

    Usage:
    boot_bank bank[1-lower bank/2-upper bank] (e.g. boot_bank 1)

Configuration
-------------

The command is part of the board code rather than of a command Kconfig
symbol of its own. On the LS1021A-TWR it is present unless the build boots
from QSPI (CONFIG_QSPI_BOOT or CONFIG_SD_BOOT_QSPI), since the CPLD banks
hold the IFC NOR flash; on the LS1012A-RDB it is always present.

Return value
------------

The return value $? is 0 (true) if the bank was selected, and 1 (false) for
a bank number the board does not have. On the LS1012A-RDB it is also 1 if
the I2C write to the expander failed, in which case the mux has not moved.
On the LS1021A-TWR the command resets the board instead of returning.

See also
--------

* :doc:`cpld_reset` for resetting the LS1021A-TWR through the same CPLD
  without changing the bank
* :doc:`lane_bank` for the other thing the LS1021A-TWR CPLD multiplexes, its
  SerDes lanes
* :doc:`qixis_reset` for the same idea on the QorIQ and Layerscape boards
  which have a QIXIS FPGA rather than a CPLD
* :doc:`cpld_cmd` for the P2041RDB, whose CPLD selects the bank and
  multiplexes its SerDes lanes through one command
