.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ahab_derive (command)

ahab_derive command
===================

Synopsis
--------

::

    ahab_derive <addr> <16|32>

Description
-----------

The ahab_derive command asks the EdgeLock Secure Enclave (ELE) of an i.MX8ULP
or i.MX9 SoC to derive a key from the hardware unique key (HUK) of the part,
and writes it to memory at *addr*. The HUK itself never leaves the enclave: it
is fused into the part and read only by the enclave, so a key derived from it
is the same on every boot of that one part and different on every other part.
That makes it the root of anything which has to be sealed to the board rather
than to an image — a disk encryption key, for instance.

addr
    where to write the derived key, in hex. The enclave writes to a buffer of
    its own and the key is copied from there, so this address needs no
    particular alignment.

16|32
    how many bytes to derive, in decimal. The enclave accepts those two sizes
    and nothing else; any other value is refused before the enclave is asked.

The derivation takes a seed as well as the HUK, and the command gives a fixed
one, the 16 bytes of the string '_ELE_AHAB_SEED_' with its terminator. Every
part therefore yields one key of each size and no more: this command is not a
key derivation function with a caller-chosen context, and two boards running it
cannot agree on a key.

Nothing is printed when the derivation succeeds. Read the key back with
:doc:`md<../md>` to see it, remembering that it is then in plain memory where
anything can read it, and that U-Boot does not clear it.

Example
-------

Deriving 32 bytes, which prints nothing, and reading them back. The output is
derived from the code rather than captured, since no board here carries the
enclave, and the key shown is of course not any real part's::

    => ahab_derive 0x88000000 32
    => md.b 0x88000000 20
    88000000: 9f 2c 41 d8 7b 0e a3 55 6c 19 f4 82 3d b7 50 e1    .,A.{..Ul...=.P.
    88000010: 0a 66 cd 93 24 5f b8 71 e7 02 1d 4c 95 3a 68 ff    .f..$_.q...L.:h.

A size the enclave does not offer, which the command refuses on its own::

    => ahab_derive 0x88000000 24
    key size can only be 16 or 32

The command insists on both arguments and shows its usage message where either
is missing::

    => ahab_derive 0x88000000
    ahab_derive - Derive the hardware unique key

    Usage:
    ahab_derive addr [16|32]
    Store at addr the derivation of the HUK on 16 or 32 bytes.

Configuration
-------------

The command is only available if CONFIG_AHAB_BOOT=y on an i.MX8ULP or i.MX9
SoC: it is built from arch/arm/mach-imx/ele_ahab.c, which only those two
families build. The i.MX8 implementation of AHAB, which talks to SECO rather
than to an enclave, has no equivalent.

Return value
------------

The return value $? is set to 0 (true) if the key was derived and written, and
to 1 (false) if the size is not 16 or 32 or the enclave refused the request.
The usage message is shown unless exactly two arguments are given.

See also
--------

* :doc:`md<../md>` for reading the derived key back out of memory
* :doc:`ahab_status<ahab_status>` for the lifecycle of the enclave which
  derives the key
* :doc:`ahab_dump<ahab_dump>` for the enclave's own log, which a refused
  derivation leaves a trace in
* :doc:`blob<../blob>` for the other way of sealing data to a part, which
  wraps it with the CAAM rather than deriving a key from the HUK

doc/imx/ahab/ holds the guides for the engine this command talks to.
