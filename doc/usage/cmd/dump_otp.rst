.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dump_otp (command)

dump_otp command
================

Synopsis
--------

::

    dump_otp

Description
-----------

The dump_otp command shows the whole of the one-time-programmable memory
block of a Rockchip SoC as a hex dump. The newer SoCs reach their fuses
through an OTP controller rather than the e-fuse block of the older ones, but
the contents serve the same purpose: among them is the chip identifier which
U-Boot turns into the 'cpuid#' and 'serial#' environment variables.

The command is a bring-up aid. Each SoC lays its memory out differently and
the driver has a read function, an offset and a size for each, so a dump is
the quickest way of telling whether the driver reads anything sensible on a
SoC it has not been tried on before.

Reading stops where the driver says the block ends, so the length of the dump
says how large the driver believes the block to be: 64 bytes on the PX30,
RK3308 and RV1126, 128 on the RK3506, RK3528 and RK3568, 256 on the RK3576 and
1024 on the RK3588. Nothing can be written, since the driver offers no write
method.

The command takes no arguments. It reads four bytes at a time, and each line
of the dump gives the offset within the block, the four bytes in hex and
their printable form.

Example
-------

This is the 64-byte block of a PX30, where the chip identifier sits at offset
7 and the rest is unprogrammed. The output is derived from the code rather
than captured, since the command needs Rockchip hardware::

    => dump_otp
    00000000: 00 00 00 00  ....
    00000004: 00 00 00 3f  ...?
    00000008: 51 62 c8 1d  Qb..
    0000000c: 9f 33 0a 74  .3.t
    00000010: 2b 56 e1 48  +V.H
    00000014: 05 9c 7a 00  ..z.
    00000018: 00 00 00 00  ....
    0000001c: 00 00 00 00  ....
    00000020: 00 00 00 00  ....
    00000024: 00 00 00 00  ....
    00000028: 00 00 00 00  ....
    0000002c: 00 00 00 00  ....
    00000030: 00 00 00 00  ....
    00000034: 00 00 00 00  ....
    00000038: 00 00 00 00  ....
    0000003c: 00 00 00 00  ....

Where the devicetree describes no OTP controller, the command says so::

    => dump_otp
    dump_otp: no misc-device found

That message is left out when CONFIG_CMD_ERR_MSG=n, in which case the command
prints nothing at all there.

Configuration
-------------

The command is only available if CONFIG_CMD_DUMP_OTP=y, which needs
CONFIG_ROCKCHIP_OTP=y. It is not built for SPL. The boards which set it are
evb-px30 and rock-3a-rk3568, the second of these so that the command can be
tested on real hardware.

Return value
------------

The return value $? is always 0 (true), including where no OTP controller is
found and where a read fails part-way through the block.

See also
--------

* :doc:`misc<misc>` for reading part of the block rather than all of it
* :doc:`fuse<fuse>` for the one-time-programmable memory of other SoCs
* :doc:`dump_efuse<dump_efuse>` for the Rockchip SoCs whose fuses are reached
  through the e-fuse block instead
