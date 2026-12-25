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

The driver refuses a read past the end of the block with -EINVAL, which is how
the command knows it has shown everything. Any other failure stops the dump
where it happened and the command reports it.

The command takes no arguments. It reads four bytes at a time, and each line
of the dump gives the offset within the block, the four bytes in hex and
their printable form.

Example
-------

This is the 128-byte block of the RK3568 on a Radxa Rock 3A, captured from
the rock3a board in the lab, where test/py/tests/test_rockchip_fuse.py runs
the command. The fuses are this part's own, so another board reports a dump
of its own::

    => dump_otp
    00000000: 52 4b 35 68  RK5h
    00000004: 02 00 fe 21  ...!
    00000008: 10 01 54 46  ..TF
    0000000c: 41 53 32 31  AS21
    00000010: 00 00 00 00  ....
    00000014: 00 00 00 17  ....
    00000018: 20 16 18 2f   ../
    0000001c: 04 07 00 00  ....
    00000020: 00 00 00 00  ....
    00000024: 00 00 00 00  ....
    00000028: 00 00 25 21  ..%!
    0000002c: 00 00 00 00  ....
    00000030: 00 00 00 00  ....
    00000034: 00 00 00 00  ....
    00000038: 00 00 00 00  ....
    0000003c: 00 00 00 00  ....
    00000040: 00 00 00 00  ....
    00000044: 00 00 00 00  ....
    00000048: 00 00 00 00  ....
    0000004c: 00 00 00 00  ....
    00000050: 00 00 00 00  ....
    00000054: 00 00 00 00  ....
    00000058: 00 00 00 00  ....
    0000005c: 00 00 00 00  ....
    00000060: 00 00 00 00  ....
    00000064: 00 00 00 00  ....
    00000068: 00 00 00 00  ....
    0000006c: 00 00 00 00  ....
    00000070: 00 00 00 00  ....
    00000074: 00 00 00 00  ....
    00000078: 00 00 00 00  ....
    0000007c: 00 00 00 00  ....

On the RK3568 the chip identifier is the sixteen bytes from offset 0xa
rather than from offset 7, which CFG_CPUID_OFFSET sets per SoC. The last 84
bytes of this part's block read as zero, so most of the dump is unprogrammed
and the printable column is the quickest way of seeing where the programmed
part ends.

Where the devicetree describes no OTP controller, the command says so and
fails::

    => dump_otp
    dump_otp: no misc-device found

Where a read fails before the end of the block, the dump stops there and the
command gives the offset it could not read::

    => dump_otp
    00000000: 00 00 00 00  ....
    dump_otp: cannot read offset 0x4 (err=-110: Connection timed out)

The error name follows the number only with CONFIG_ERRNO_STR=y, which every
board carrying the command sets. Both messages are left out when
CONFIG_CMD_ERR_MSG=n, in which case the command prints
'dump_otp: failed, err <n>' in their place, with the same error number.

Configuration
-------------

The command is only available if CONFIG_CMD_DUMP_OTP=y, which needs
CONFIG_ROCKCHIP_OTP=y. It is not built for SPL. The boards which set it are
evb-px30 and rock-3a-rk3568, the second of these so that the command can be
tested on real hardware.

Return value
------------

The return value $? is 0 (true) where the whole block was dumped, and 1
(false) where no OTP controller was found or a read failed before the end of
the block. The dump shows as much as could be read either way.

See also
--------

* :doc:`misc<../misc>` for reading part of the block rather than all of it
* :doc:`fuse<../fuse>` for the one-time-programmable memory of other SoCs
* :doc:`dump_efuse<dump_efuse>` for the Rockchip SoCs whose fuses are reached
  through the e-fuse block instead
