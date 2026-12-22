.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: set_priblob_bitfield (command)

set_priblob_bitfield command
============================

Synopsis
--------

::

    set_priblob_bitfield

Description
-----------

The set_priblob_bitfield command writes 3 into the PRIBLOB field of the CAAM
Security Configuration Register (SCFGR) of an i.MX6 or i.MX8M part. That
setting stops CAAM deriving the blob key from the private key any longer, so
no further blob can be made which the boot ROM would accept — including a blob
of the key used to encrypt the boot image.

It is the last step of locking down a board set up for encrypted boot: once an
encrypted image and its DEK blob are in place, leaving blob generation open
means anyone with a U-Boot prompt can wrap a key of their own. The code's own
comment asks for the field to be set as soon as the encrypted boot image is
ready.

Note the register is not fuses, so the setting lasts until the next reset and
has to be made again on every boot — which is why this is a command rather
than something U-Boot does once.

The command takes no arguments — it writes the constant 3 and nothing else —
and it does not check for any, so anything typed after it is ignored. It
reads the register back and prints the two bits as they now stand, which is
the only way to tell whether the write took.

Example
-------

The output is derived from the code rather than captured, since no i.MX board
is in reach of the test lab::

    => set_priblob_bitfield
    New priblob setting = 0x3

Configuration
-------------

The command is available if CONFIG_CMD_PRIBLOB=y, which needs CONFIG_HAS_CAAM
and CONFIG_IMX_HAB, and is further limited to i.MX6 and i.MX8M, the two
families whose headers define CAAM_BASE_ADDR. The option is not set by default,
so a board which wants the command has to say so in its defconfig;
aristainetos2c does.

Return value
------------

The return value $? is always 0 (true). The command has no error path: it sets
two bits in a register and prints what the register then holds, so a write
which the hardware does not accept shows in the printed value rather than in
the return value.

See also
--------

* :doc:`dek_blob<dek_blob>` for making the blob which this command then stops
  anyone else from making
* :doc:`blob<../blob>` for the generic CAAM blob commands, which this setting
  also affects
* :doc:`fuse<../fuse>` for the rest of locking an i.MX part down, which is held
  in fuses rather than in a register
