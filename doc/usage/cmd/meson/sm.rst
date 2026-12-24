.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: sm (command)

sm command
==========

Synopsis
--------

::

    sm serial <address>
    sm reboot_reason [name]
    sm efuseread <offset> <size> <address>
    sm efusewrite <offset> <size> <address>
    sm efusedump <offset> <size>

Description
-----------

The sm command requests services from the secure monitor of an Amlogic
Meson SoC, which runs at a higher privilege level than U-Boot and is the
only thing able to reach the chip's one-time-programmable (OTP) memory.
The services available are the chip's unique serial number, the reason for
the last reboot and access to the efuse memory.

Every numeric argument is parsed with a base of 0, so it is read as decimal
unless it starts with 0x. That is unlike most U-Boot commands, which read
an address as hex whether or not it is prefixed.

sm serial
    Read the chip's unique 12-byte serial number and write it to memory at
    <address>, in big-endian order. The number identifies the particular
    die and is held in OTP storage.

sm reboot_reason
    Show the reason for the last reboot, as one of the names in the table
    below followed by its value in hex. Given a [name], set the environment
    variable of that name to the reason instead and print nothing.

sm efuseread
    Read <size> bytes of efuse memory, starting at <offset>, into memory at
    <address>.

sm efusewrite
    Write <size> bytes from memory at <address> into the efuse memory,
    starting at <offset>. Efuse memory is one-time programmable: a bit
    which has been written cannot be cleared again.

sm efusedump
    Read <size> bytes of efuse memory, starting at <offset>, and show them
    as a hex dump with the efuse offset in the address column. Nothing is
    written to memory, so this needs no address.

The reboot reason comes from the AO secure register rather than from a call
to the monitor, and is one of:

=====  ==================
Value  Name
=====  ==================
0      cold_boot
1      normal
2      recovery
3      update
4      fastboot
5      suspend_off
6      hibernate
7      bootloader
8      shutdown_reboot
9      rpmbp
11     crash_dump
12     kernel_panic
13     watchdog_reboot
=====  ==================

Any other value, 10 among them, shows as 'unknown'.

Example
-------

This is on a Khadas VIM3 (Amlogic A311D). The serial number and the efuse
contents belong to the individual chip, so they differ from one board to
the next.

Read the serial number into memory and show it::

    => sm serial 0x08000000
    => md.b 0x08000000 c
    08000000: 21 c5 a3 7e 36 42 5f 09 b4 27 1a 8d              !..~6B_..'..

Show the reason for the last reboot, then put it in an environment variable
instead::

    => sm reboot_reason
    reboot reason: cold_boot (0)
    => sm reboot_reason bootreason
    => printenv bootreason
    bootreason=cold_boot

Dump 16 bytes of the efuse memory from offset 0x20::

    => sm efusedump 0x20 0x10
    00000020: 4d 32 31 44 00 00 00 00 21 c5 a3 7e 36 42 5f 09  M21D....!..~6B_.

Configuration
-------------

The command is only available if CONFIG_CMD_MESON=y, which is the default
on an Amlogic board. It needs the secure-monitor driver to make its calls
with, which CONFIG_ARCH_MESON selects.

Return value
------------

The return value $? is 0 (true) if the service was provided and 1 (false)
if the call fails, if no sub-command is named or if a sub-command is given
too few arguments; in the last two cases the command shows its usage
message. A failed call reports itself from the driver, with a line such as
'Failed to read efuse memory (-22)', so the command itself prints nothing
in that case.

See also
--------

* :doc:`fuse<../fuse>` for the OTP interface used on SoCs which have no secure
  monitor in the way
* :doc:`smc<../smc>` for making a secure-monitor call by hand, rather than
  through one of the services here
* :doc:`md<../md>` for showing the serial number once it is in memory
* :doc:`printenv<../printenv>` for reading back a reboot reason stored in the
  environment
