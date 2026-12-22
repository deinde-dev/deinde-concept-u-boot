.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mfgprot (command)

mfgprot command
===============

Synopsis
--------

::

    mfgprot pubk
    mfgprot sign <data_addr> <size>

Description
-----------

The mfgprot command uses the Manufacturing Protection feature of the CAAM
block on an i.MX7 or i.MX8M part. The part holds a private key which it will
never reveal, derived from its fuses and available only once secure boot is
closed; CAAM can sign with that key and can give out the matching public key.
A factory can then check that a board is the one it thinks it is, by asking it
to sign a challenge and verifying the signature against the public key
recorded when the board was made.

The curve is NIST P-256, so the public key is 64 bytes and each half of the
signature is 32 bytes.

The command prints its results as hex on the console rather than writing them
to memory, so a script which needs the bytes has to capture the console
output.

mfgprot pubk
~~~~~~~~~~~~

This asks CAAM for the public key and prints its 64 bytes as one unbroken hex
string under a 'Public key:' heading.

mfgprot sign
~~~~~~~~~~~~

This signs *size* bytes of memory at *data_addr*. CAAM hashes the message with
SHA-256 and signs the digest, and the command prints four things: the message
itself as space-separated hex bytes, the 32-byte digest, and the two 32-byte
halves of the ECDSA signature, labelled 'C' and 'd'.

data_addr
    address of the message to sign, in hex

size
    length of the message in bytes, in **decimal**, unlike the address

The whole message is printed back, so a large one gives a great deal of
output: the command is meant for a challenge of a few bytes, not for a file.

Example
-------

The output is derived from the code rather than captured, since no i.MX board
is in reach of the test lab, and the key and signature bytes shown are made
up.

This reads the public key of the part::

    => mfgprot pubk
    Public key:
    A4A1B2C3D4E5F60718293A4B5C6D7E8F9A0B1C2D3E4F5061728394A5B6C7D8E9F00112233445566778899AABBCCDDEEF1032547698BADCFE0123456789ABCDEF

This signs an eight-byte challenge which has been written to memory::

    => mw.l 0x80800000 0x12345678
    => mw.l 0x80800004 0x9abcdef0
    => mfgprot sign 0x80800000 8
    Message: 78 56 34 12 F0 DE BC 9A
    Message Representative Digest(SHA-256):
    A4A1B2C3D4E5F60718293A4B5C6D7E8F9A0B1C2D3E4F5061728394A5B6C7D8E9
    Signature:
    C:
    F00112233445566778899AABBCCDDEEF1032547698BADCFE0123456789ABCDEF
    d:
    1032547698BADCFE0123456789ABCDEFF00112233445566778899AABBCCDDEEF

Configuration
-------------

The command is available if CONFIG_FSL_MFGPROT=y, which needs CONFIG_IMX_HAB
and either i.MX7 or i.MX8M. The option is not set by default, so a board which
wants the command has to say so in its defconfig; mx7dsabresd does.

The feature is a property of the part rather than of U-Boot: CAAM will only
give out the key or a signature once the part is closed, so on an open part
the command reports an error from the job ring.

Return value
------------

The return value $? is 0 (true) when the key or signature has been printed. It
is 1 (false) when a buffer cannot be allocated or mapped, and reports CAAM's
own error otherwise, which hush shows as a $? two less than the error number.

Giving no sub-command, or one which is neither *pubk* nor *sign*, shows the
usage message and gives 1, as does ``mfgprot sign`` without both of its
arguments.

See also
--------

* :doc:`dek_blob<dek_blob>` for the other CAAM command used in the factory,
  which wraps the key an encrypted boot image is built with
* :doc:`fuse<../fuse>` for the fuses this key is derived from, and for closing
  the part
* :doc:`hash<../hash>` for computing a SHA-256 digest in software, which is
  what CAAM does here in hardware
