.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_sec_fuse_prog (command)

ahab_sec_fuse_prog command
==========================

Synopsis
--------

::

    ahab_sec_fuse_prog <addr>

Description
-----------

The ahab_sec_fuse_prog command programs the secure fuses of an i.MX8ULP or
i.MX9 SoC from a signed message block at *addr*. Those fuses are the ones the
EdgeLock Secure Enclave (ELE) keeps to itself: it writes one only when asked by
a message block signed with a key the part already trusts, so that a fuse which
decides what the part will boot cannot be changed by code running on it. The
block is prepared off the board, by the signing tool, and loaded into memory
like any other image.

addr
    the address the signed message block has been loaded to, in hex. The
    command reads the first word there to find the block's size, so the
    address must be where a block really is: it checks neither alignment nor
    whether the address is memory at all.

A signed message block starts with the same header word as a container: a
version byte, a 16-bit length, and a tag which is 0x89 for a message block
rather than the 0x87 of a container. The command accepts only a tag of 0x89
with a version of 0 and reports the word it found where that does not hold,
which is what pointing it at a container looks like.

The enclave's answer is a response word of the same shape as an AHAB event,
and the command prints it whether the write succeeded or failed. Where it
failed the enclave call also names the fuse row it stopped at, which is the
only account of how far the write got: a message block naming several fuses is
not written atomically.

Example
-------

Programming a block which the enclave accepts. The output is derived from the
code rather than captured, since no board here carries the enclave::

    => ahab_sec_fuse_prog 0x88000000
    Signed Message block at 0x88000000, size 0x1b4
    Program secure fuse completed, response 0x29100d6

One which it refuses, having already programmed part of it. The failing row is
the one the enclave stopped at::

    => ahab_sec_fuse_prog 0x88000000
    Signed Message block at 0x88000000, size 0x1b4
    Error: ele_write_secure_fuse: ret -5, response 0x291aa29, failed fuse row index 42
    Program secure fuse failed, response 0x291aa29

An address holding a container rather than a message block, whose tag is 0x87
and so appears in the top byte of the word::

    => ahab_sec_fuse_prog 0x88000000
    Wrong Signed message block format, header 0x8701b400

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y on an i.MX8ULP or i.MX9
SoC: it is built from arch/arm/mach-imx/ele_ahab.c, which only those two
families build. The i.MX8 implementation of AHAB, which talks to SECO rather
than to an enclave, has no equivalent.

Return value
------------

The return value $? is set to 0 (true) if the enclave reported that it
programmed the fuses, and to 1 (false) if the header is not that of a signed
message block or the enclave refused the write. The usage message is shown if
no address is given.

See also
--------

* :doc:`fuse<../fuse>` for the fuses the SoC can program itself, the SRK hash
  among them, which need no signed message block
* :doc:`ahab_status<ahab_status>` for the lifecycle and the events of the
  enclave whose fuses this command writes
* :doc:`ahab_commit<ahab_commit>` for the other way fuses are written, from the
  revocation information in an authenticated container
* :doc:`ahab_return_lifecycle<ahab_return_lifecycle>` for the other command
  taking a signed message block, which moves the lifecycle rather than
  programming fuses
* :doc:`ahab_dump<ahab_dump>` for the enclave's own log, which a refused write
  leaves a trace in

doc/imx/ahab/ holds the guides for provisioning and signing.
