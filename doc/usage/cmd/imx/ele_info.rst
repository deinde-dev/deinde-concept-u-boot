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
    the same value in words. The reply carries a full word here and a part may
    set bits above the lifecycle itself: the i.MX93 FRDM in the lab reports
    0x3040010, so a script which compares the whole word against one of the
    values above finds no match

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

This is an i.MX93 FRDM board, captured from the mx93 board in the lab, where
test/py/tests/test_ele.py runs the command. Its ELE firmware is older than
the post-quantum reply, so there is no OEM PQC SRKH block. The identifier
and the two hashes are this part's own, while the all-zero OEM key hash is
what any unfused board gives::

    => ele_info
    SOC: 0xa1009300
    LC: 0x3040010

    UID:
    00000000: 830825bb 2043050e 77fb2cbe 884df7bd  .%....C .,.w..M.

    SHA256 ROM PATCH:
    00000000: 8e33b0e9 920a4a5f 4c765f02 d2e2ea5e  ..3._J..._vL^...
    00000010: 1c21e16b e451ee77 6ae39e9a 87d58571  k.!.w.Q....jq...

    SHA FW:
    00000000: 0e1bc311 f5bd2942 2c07fa23 476b5302  ....B)..#..,.SkG
    00000010: f0e5f54c b991b5c2 2489440b ec1467f6  L........D.$.g..

    OEM SRKH:
    00000000: 00000000 00000000 00000000 00000000  ................
    00000010: 00000000 00000000 00000000 00000000  ................
    00000020: 00000000 00000000 00000000 00000000  ................
    00000030: 00000000 00000000 00000000 00000000  ................

    STATE: 0xca0203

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
