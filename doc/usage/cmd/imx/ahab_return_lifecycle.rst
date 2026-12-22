.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_return_lifecycle (command)

ahab_return_lifecycle command
=============================

Synopsis
--------

::

    ahab_return_lifecycle <addr>

Description
-----------

The ahab_return_lifecycle command moves an i.MX8ULP or i.MX9 SoC into the OEM
field return lifecycle, from a signed message block at *addr*. It is the one
way back from a closed part: the field return state lets the owner of the SRK
run unsigned code again, so that a part which has come back from the field can
be examined. Because that is also exactly what an attacker would want, the
EdgeLock Secure Enclave (ELE) makes the move only when asked by a message block
signed with the OEM SRK, which is why there is no bare form of this command.

addr
    the address the signed message block has been loaded to, in hex. The
    command reads the first word there to find the block's size, so the
    address must be where a block really is: it checks neither alignment nor
    whether the address is memory at all.

The block has the same header as the one
:doc:`ahab_sec_fuse_prog<ahab_sec_fuse_prog>` takes — a version byte, a 16-bit
length and the tag 0x89 — and the command reports the word it found where
that does not hold. The move is recorded in the fuses, so it takes effect
from the next reset rather than at once;
:doc:`ahab_status<ahab_status>` after a reboot is the way to see the new
lifecycle, which reads as Field Return OEM.

The field return state reads as 0x40 on i.MX8ULP and i.MX93, and as 0x100 on
i.MX94, i.MX95 and i.MX952, which have an extra state below it.

Example
-------

A move the enclave accepts. The output is derived from the code rather than
captured, since no board here carries the enclave::

    => ahab_return_lifecycle 0x88000000
    Signed Message block at 0x88000000, size 0x1b4
    Return lifecycle completed, response 0x2a000d6

One it refuses, because the part is in a lifecycle the move cannot start from.
The response word names the reason, as an AHAB event does::

    => ahab_return_lifecycle 0x88000000
    Signed Message block at 0x88000000, size 0x1b4
    Error: ele_return_lifecycle_update: ret -5, response 0x2a0f229, failed fuse row index 0
    Return lifecycle failed, response 0x2a0f229

An address holding a container rather than a message block, whose tag is 0x87
and so appears in the top byte of the word::

    => ahab_return_lifecycle 0x88000000
    Wrong Signed message block format, header 0x8701b400

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y on an i.MX8ULP or i.MX9
SoC: it is built from arch/arm/mach-imx/ele_ahab.c, which only those two
families build. The i.MX8 implementation of AHAB, which talks to SECO rather
than to an enclave, has no equivalent.

Return value
------------

The return value $? is set to 0 (true) if the enclave accepted the move, and
to 1 (false) if the header is not that of a signed message block or the enclave
refused it. The usage message is shown if no address is given.

See also
--------

* :doc:`ahab_close<ahab_close>` for the move in the other direction, to OEM
  closed, which needs no signed message block
* :doc:`ahab_status<ahab_status>` for the lifecycle this command changes, and
  for confirming the change after a reset
* :doc:`ahab_sec_fuse_prog<ahab_sec_fuse_prog>` for the other command taking a
  signed message block, which programs fuses rather than moving the lifecycle
* :doc:`ahab_dump<ahab_dump>` for the enclave's own log, which a refused move
  leaves a trace in

doc/imx/ahab/ holds the guides for signing a message block.
