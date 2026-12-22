.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: blob (command)

blob command
============

Synopsis
--------

::

    blob enc <src> <dst> <len> <key_mod>
    blob dec <src> <dst> <len> <key_mod>

Description
-----------

The blob command wraps a region of memory into a blob, and unwraps it again.
A blob holds the data encrypted under a key which the SoC's security block
derives from a secret fused into the chip, so only the same chip can unwrap it.
That makes a blob a way of keeping a secret — a disk-encryption key, say —
across a power cycle without holding it anywhere a reader can get at it.

*enc* reads len bytes from src and writes the blob to dst. A blob carries 48
bytes of its own, so it occupies len + 48 bytes: 32 for the encrypted key which
protects the data and 16 for the MAC which covers them both.

*dec* does the reverse, reading a len + 48 byte blob from src and writing the
len bytes of data it holds to dst. The length given to both sub-commands is
therefore the length of the *data*, not of the blob. Only the first three
letters of the operation are checked, so *encap* and *decap* work as well.

src
    address of the data to wrap, or of the blob to unwrap

dst
    address to write the blob to, or the data unwrapped from it

len
    number of bytes of data, not counting the 48 bytes a blob adds

key_mod
    address of the key modifier, which is 16 bytes long

All four are read as hexadecimal. The key modifier is mixed into the key the
security block derives, so the same modifier must be given to *dec* as to
*enc*, and data wrapped under one modifier cannot be unwrapped under another.
It is not itself a secret.

All three addresses have to be aligned to the cache-line size
(ARCH_DMA_MINALIGN), since the security block reaches memory by DMA and the
driver flushes whole cache lines around each buffer.

Example
-------

This wraps 64 bytes on an LS1046A board, unwraps them to a third address and
compares the two, using :doc:`mw<mw>` to lay down a key modifier of 0x5a bytes
and the data itself::

    => mw.b 81000000 5a 10
    => mw.b 81001000 a5 40
    => blob enc 81001000 81002000 40 81000000

    Encapsulating data to form blob
    Blob encapsulation successful.
    => blob dec 81002000 81003000 40 81000000

    Decapsulating blob to get data
    Blob decapsulation successful.
    => cmp.b 81001000 81003000 40
    Total of 64 byte(s) were the same

The blob at 0x81002000 is 0x70 bytes long and differs from one chip to the
next, so there is nothing useful to show of it here.

An address which is not cache-line aligned is refused before the security
block is asked to do anything::

    => blob enc 81001001 81002000 40 81000000
    Error: blob_encap: Address arguments are not aligned!

Configuration
-------------

The command is only available if CONFIG_CMD_BLOB=y, which needs a security
block supporting version 4 or later of the blob protocol
(CONFIG_SYS_FSL_SEC_COMPAT). NXP's chain-of-trust support implies it, so the
boards which have it are the NXP ones built for secure boot.

Return value
------------

The return value $? is 0 (true) if the data is wrapped or unwrapped. It is 1
(false), with the usage message, when the operation is neither *enc* nor *dec*
or the command line does not hold the operation and its four arguments.

Any other failure comes back as the driver's own negative error code, which
hush reports as a $? two less than the error number: an unaligned address gives
-EINVAL and so shows as 20.

See also
--------

* :doc:`aes<aes>` for encrypting a region of memory under a key which is itself
  held in memory
* :doc:`md<md>` for showing the data a blob is made from, or the data unwrapped
  from one
* :doc:`dek_blob<imx/dek_blob>` for wrapping a data-encryption key on i.MX, in
  the format the HAB boot ROM expects
* :doc:`ahab_derive<imx/ahab_derive>` for sealing data to an i.MX8ULP or i.MX9
  part through a key derived from its hardware unique key, rather than by
  wrapping it
* :doc:`set_priblob_bitfield<imx/set_priblob_bitfield>` for stopping the CAAM
  block of an i.MX part making any further blob at all
