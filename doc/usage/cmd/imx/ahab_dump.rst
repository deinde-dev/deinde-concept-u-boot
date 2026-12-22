.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_dump (command)

ahab_dump command
=================

Synopsis
--------

::

    ahab_dump

Description
-----------

The ahab_dump command prints the debug buffer of the EdgeLock Secure Enclave
(ELE) of an i.MX8ULP or i.MX9 SoC, as 32-bit words in hex, one to the line. It
is a debugging aid of last resort: where
:doc:`ahab_status<ahab_status>` names the events the enclave recorded, this
command shows the raw log behind them, which NXP's own tooling interprets.

The command asks the enclave for its debug buffer repeatedly, taking up to 32
words at a time, and prints each word it is given. The first word of every
reply is the reply header rather than log data. A reply holding nothing but
that header ends the dump, and so does any reply shorter than 21 words, which
is how the enclave says there is no more to come.

Nothing is printed where the buffer is empty: the first reply is then the
header alone and the command stops at once, successfully. A part which has
booted without trouble is the usual reason for that.

The command takes no options and no arguments. Reading the buffer does not
clear it.

Example
-------

A part whose enclave has something to report. Each line is one word of the
reply, printed with no padding, the first being the reply header; what the
rest hold depends on the enclave firmware, so the words below stand in for
whatever the buffer of a given part contains. The output is derived from the
code rather than captured, since no board here carries the enclave::

    => ahab_dump
    0x17002106
    0x1
    0x87
    0xf0
    0x29

Where the enclave cannot be reached the call reports the failure and the
command adds its own line::

    => ahab_dump
    ele dev is not initialized
    Error in dump AHAB log

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y on an i.MX8ULP or i.MX9
SoC: it is built from arch/arm/mach-imx/ele_ahab.c, which only those two
families build. The i.MX8 implementation of AHAB, which talks to SECO rather
than to an enclave, has no equivalent.

Return value
------------

The return value $? is set to 0 (true) if the buffer was read, however many
words that came to, including none at all. On failure the command returns a
negative error code rather than 1, which the command framework passes out as it
is, so $? does not read 1 there as it does for most commands.

See also
--------

* :doc:`ahab_status<ahab_status>` for the events the enclave recorded, which is
  the report to read before this one
* :doc:`auth_cntr<auth_cntr>` for the command whose failures the log behind this
  dump records
* :doc:`ahab_commit<ahab_commit>` for committing to the fuses what an
  authenticated container asked for
* :doc:`ahab_sec_fuse_prog<ahab_sec_fuse_prog>` for programming a fuse from a
  signed message block, whose failures this dump records
* :doc:`ahab_return_lifecycle<ahab_return_lifecycle>` for moving a part to OEM
  field return, whose failures it records too
* :doc:`ahab_derive<ahab_derive>` for deriving a key from the hardware unique
  key of the same enclave

doc/imx/ahab/ holds the guides for signing a container and closing a device.
