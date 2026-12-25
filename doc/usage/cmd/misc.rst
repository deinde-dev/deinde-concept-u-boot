.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: misc (command)

misc command
============

Synopsis
--------

::

    misc list
    misc read <name> <offset> <addr> <len>
    misc write <name> <offset> <addr> <len>

Description
-----------

The misc command reaches devices of the misc uclass, which collects devices
that fit no more specific class: one-time-programmable memory, a system
controller, a board-management chip. Each such device may offer a byte-wide
address space, and this command copies bytes between that space and U-Boot's
memory.

A driver need not provide either method, since the uclass is also used by
devices which are only reached through a driver of their own. The command
says so rather than failing, so a listing is the only sub-command every
device supports.

misc list
~~~~~~~~~

This shows the name, sequence number and driver of each misc device. Every
device is probed, since the uclass is walked with *uclass_first_device()*, so
a device whose driver fails to start is left out of the listing.

misc read
~~~~~~~~~

This reads *len* bytes from *offset* of the device and writes them to memory
at *addr*. What an offset means is the device's own business: in a
one-time-programmable device it is usually a byte offset into the fuses.

misc write
~~~~~~~~~~

This takes *len* bytes from memory at *addr* and writes them to *offset* of
the device. On a device whose contents are programmed once this cannot be
undone, so check the address and the length before running it.

name
    name of the device, as shown in the first column of *misc list*. The
    sequence number is not accepted

offset
    offset within the device, in hex

addr
    memory address to read into or write from, in hex

len
    number of bytes to transfer, in hex

Example
-------

This uses the misc device of the sandbox test devicetree, which holds 128
bytes of memory and starts with the MAC address of one of the emulated
Ethernet devices at offset 0x10::

    => misc list
    Device               Index     Driver
    -------------------------------------
    clk-test                 0 sandbox_clk_test
    clk-test2                1 sandbox_clk_test
    clk-test3                2 sandbox_clk_test
    clk-test4                3 sandbox_clk_test
    interconnect-test-0      4 sandbox_interconnect_test
    interconnect-test-1      5 sandbox_interconnect_test
    mbox-test                6 sandbox_mbox_test
    misc-test                7 misc_sandbox
    power-domain-test        8 sandbox_power_domain_test
    reset-ctl-test           9 sandbox_reset_test
    dev-prop-test           10 sandbox_dev_prop_test
    dev-prop-test2          11 sandbox_dev_prop_test
    dev-prop-single         12 sandbox_dev_prop_single
    sandbox_scmi            13 sandbox-scmi_devices
    syscon-reset-test       14 misc_sandbox
    => misc read misc-test 10 1000000 6
    => md.b 1000000 6
    01000000: 02 00 11 22 33 46                                ..."3F
    => mw.b 1000100 ab 4
    => misc write misc-test 20 1000100 4
    => misc read misc-test 20 1000200 4
    => md.b 1000200 4
    01000200: ab ab ab ab                                      ....

A device which offers neither method reports that, and a name which matches no
device is an error::

    => misc read clk-test 0 1000000 4
    The device does not support read
    => misc read nodev 0 1000000 4
    Unable to find device nodev
    Command 'read' failed: Error -19

Configuration
-------------

The command is only available if CONFIG_CMD_MISC=y.

Return value
------------

The return value $? is 0 (true) if the sub-command did its work, and 1
(false) if the device could not be found, if the transfer failed or if only
part of it was done. A device which does not offer the method asked for is
not an error: the command reports it and returns 0.

See also
--------

* :doc:`dm<dm>` for listing every device, with the misc ones among them
* :doc:`md<md>` for showing the memory a read has filled
* :doc:`mw<mw>` for preparing the memory a write is to take
* :doc:`fuse<fuse>` for one-time-programmable memory on boards which reach it
  through their own command rather than this one
* :doc:`sysid<socfpga/sysid>` for the Altera system-identity peripheral, which
  is a misc device with a command of its own
* :doc:`gsc<gateworks/gsc>` for the Gateworks System Controller, another misc
  device with a command of its own
* :doc:`dump_efuse<rockchip/dump_efuse>` for a hex dump of the whole e-fuse
  block of a Rockchip SoC, which is a misc device too
* :doc:`dump_otp<rockchip/dump_otp>` for the same on the Rockchip SoCs which
  have an OTP controller
