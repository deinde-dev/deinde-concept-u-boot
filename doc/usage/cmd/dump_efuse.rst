.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dump_efuse (command)

dump_efuse command
==================

Synopsis
--------

::

    dump_efuse

Description
-----------

The dump_efuse command shows the whole of the e-fuse block of a Rockchip SoC
as a hex dump. The block holds a few dozen bytes written once during
manufacture, among them the chip identifier which U-Boot turns into the
'cpuid#' and 'serial#' environment variables.

The command is a bring-up aid. Each SoC lays its fuses out differently and the
driver has a read function, an offset and a size for each, so a dump is the
quickest way of telling whether the driver reads anything sensible on a SoC it
has not been tried on before.

Reading stops where the driver says the block ends, so the length of the dump
says how large the driver believes the block to be: 32 bytes on the RK3036,
RK3066A, RK3188, RK3228, RK3288 and RK3328, 64 on the RK3128 and 128 on the
RK3399. Nothing can be written, since the driver offers no write method.

The driver refuses a read past the end of the block with -EINVAL, which is how
the command knows it has shown everything. Any other failure stops the dump
where it happened and the command reports it.

The command takes no arguments. It reads four bytes at a time, and each line
of the dump gives the offset within the block, the four bytes in hex and
their printable form.

Example
-------

This is a 32-byte block on an RK3288, where the chip identifier sits at
offset 7 and the rest is unprogrammed. The output is derived from the code
rather than captured, since the command needs Rockchip hardware::

    => dump_efuse
    00000000: 00 00 00 00  ....
    00000004: 00 00 00 b4  ....
    00000008: 2e 41 62 9c  .Ab.
    0000000c: 0f 1e 7d 51  ..}Q
    00000010: 6b 3f 24 18  k?$.
    00000014: 59 8c 2b 00  Y.+.
    00000018: 00 00 00 00  ....
    0000001c: 00 00 00 00  ....

Where the devicetree describes no e-fuse block, the command says so and
fails::

    => dump_efuse
    dump_efuse: no misc-device found

Where a read fails before the end of the block, the dump stops there and the
command gives the offset it could not read::

    => dump_efuse
    00000000: 00 00 00 00  ....
    dump_efuse: cannot read offset 0x4 (err=-110: Connection timed out)

The error name follows the number only with CONFIG_ERRNO_STR=y, which every
board carrying the command sets. Both messages are left out when
CONFIG_CMD_ERR_MSG=n, in which case the command prints
'dump_efuse: failed, err <n>' in their place, with the same error number.

Configuration
-------------

The command is only available if CONFIG_CMD_DUMP_EFUSE=y, which needs
CONFIG_ROCKCHIP_EFUSE=y. It is not built for SPL. The boards which set it are
firefly-rk3288 and rock2, the second of these so that the command can be
tested on real hardware.

Return value
------------

The return value $? is 0 (true) where the whole block was dumped, and 1
(false) where no e-fuse block was found or a read failed before the end of
the block. The dump shows as much as could be read either way.

See also
--------

* :doc:`misc<misc>` for reading part of the block rather than all of it
* :doc:`fuse<fuse>` for the one-time-programmable memory of other SoCs
* :doc:`dump_otp<dump_otp>` for the Rockchip SoCs whose fuses are reached
  through the OTP controller instead
