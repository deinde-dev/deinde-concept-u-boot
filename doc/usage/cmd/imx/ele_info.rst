.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ele_info (command)

ele_info command
================

Synopsis
--------

::

    ele_info

Description
-----------

The ele_info command asks the EdgeLock Enclave (ELE) of an i.MX9 part who it
is and what state it is in, and prints the reply. The ELE is the security
subsystem of the SoC: it holds the keys, measures the firmware and tracks the
part's lifecycle, and U-Boot talks to it over a messaging unit.

The command takes no arguments. An extra argument is accepted and ignored,
but the command is declared as one which takes no options, so where
CONFIG_CMD_ARG_CHECK is enabled an option such as 'ele_info -x' shows the
usage message.

The reply is a 256-byte structure which the ELE writes itself, so the command
has to give it somewhere to write. That place is fixed rather than allocated:
the last 256 bytes of the 2MB above CONFIG_PPL_TEXT_BASE — 0x803fff00 on a
board whose U-Boot proper is linked at 0x80200000 — because the ELE cannot
reach all of DRAM. Whatever is there is overwritten.

The fields printed are:

SOC
    the part. The low 16 bits are the part number, 0x9300 for i.MX93, and the
    top byte is the silicon revision, counting from 0xa0 for the first one

LC
    the lifecycle, as a single bit. The meaning of each bit differs between
    the parts: on i.MX91 and i.MX93 it is 0x1 blank, 0x2 FAB, 0x4 NXP
    provisioned, 0x8 OEM open, 0x20 OEM closed, 0x40 field return OEM, 0x80
    field return NXP, 0x100 OEM locked and 0x200 bricked, while i.MX94,
    i.MX95 and i.MX952 use 0x1 blank, 0x2 FAB default, 0x4 FAB, 0x8 NXP
    provisioned, 0x10 OEM open, 0x20 OEM secure world closed, 0x40 OEM
    closed, 0x80 OEM locked, 0x100 field return OEM, 0x200 field return NXP
    and 0x400 bricked. The :doc:`ahab_status<../ahab_status>` command prints
    the same value in words

UID
    the part's unique identifier, 16 bytes

SHA256 ROM PATCH
    the hash of the ROM patch the ELE is running, 32 bytes

SHA FW
    the hash of the ELE firmware, 32 bytes

OEM SRKH
    the hash of the OEM super-root key table, 64 bytes. It is zero on a part
    whose keys have not been fused, which is the normal state of a development
    board

STATE
    the ELE's own state word

OEM PQC SRKH
    the hash of the post-quantum super-root key table, 64 bytes. It is only
    printed when the ELE's reply is the full 256 bytes; older firmware returns
    a shorter one and the block is left out

Each block of bytes is shown by ``print_buffer()`` as 32-bit words with the
offset from the start of that block, so every block begins again at
``00000000``.

Example
-------

The output is derived from the code rather than captured, since this session
cannot run U-Boot on an i.MX9 board. The values are made up, bar the
all-zero OEM key hash, which is what an unfused board gives.

This is an i.MX93 whose ELE firmware is older than the post-quantum reply, so
there is no OEM PQC SRKH block::

    => ele_info
    SOC: 0xa1009300
    LC: 0x8

    UID:
    00000000: 670b0f62 747f1fa9 bec51b15 10715b74  b..g...t....t[q.

    SHA256 ROM PATCH:
    00000000: c3cb1d9f 600d355c e08bf927 3bb4c8f5  ....\5.`'......;
    00000010: b752ca42 c0594460 aae32bc4 473d9188  B.R.`DY..+....=G

    SHA FW:
    00000000: 3110ccf3 573a4236 90505797 361dbc7e  ...16B:W.WP.~..6
    00000010: ac85297e 6d973863 9f435a4d 4a3f3250  ~)..c8.mMZC.P2?J

    OEM SRKH:
    00000000: 00000000 00000000 00000000 00000000  ................
    00000010: 00000000 00000000 00000000 00000000  ................
    00000020: 00000000 00000000 00000000 00000000  ................
    00000030: 00000000 00000000 00000000 00000000  ................

    STATE: 0x0

A board with no ELE device bound reports that from the API below the
command, and then the command reports it as well::

    => ele_info
    ele dev is not initialized
    Get ELE info failed, resp 0x0, ret -19

Configuration
-------------

The command is built on every i.MX9 board: arch/arm/mach-imx/imx9/Makefile
adds misc.o to U-Boot proper without a CONFIG of its own.

Return value
------------

The return value $? is 0 (true) when the ELE has answered, and 1 (false) when
the message fails. Nothing else can go wrong: the command does not interpret
what it prints.

Where CONFIG_CMD_ERR_MSG is disabled the command's own message is left out
and the command framework reports 'ele_info: failed, err -19' in its place,
with the error number the ELE API gave. That API's own line is a plain
printf() and appears either way.

See also
--------

* :doc:`ahab_status<../ahab_status>` for the AHAB subsystem the same ELE
  implements, and the lifecycle in words rather than as a bit
* :doc:`fuse<../fuse>` for reading and writing the fuses which hold the key
  hashes this command reports
* :doc:`v2x_status<v2x_status>` for the state of the V2X block beside the ELE
