.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dek_blob (command)

dek_blob command
================

Synopsis
--------

::

    dek_blob <src> <dst> <len>

Description
-----------

The dek_blob command wraps a Data Encryption Key in a blob which only the part
it was made on can unwrap. It is part of the encrypted boot of an i.MX part:
the boot image is encrypted with a DEK, and the DEK itself cannot be shipped in
the clear, so it is encapsulated on the target with a key derived from the
part's own fuses. The result is appended to the signed image, and the boot ROM
unwraps it on every boot.

The key goes in at *src* and the blob comes out at *dst*, both as addresses in
memory. The command does not read or write any storage, so the blob has to be
loaded and saved with the usual commands around it.

src
    address of the key, in hex

dst
    address to write the blob to, in hex

len
    length of the key in **bits**, in decimal: 128, 192 or 256. Note this is
    not bytes, unlike almost every other length a U-Boot command takes.

The blob is longer than the key. Every back end adds 32 bytes of blob key
encryption key and 16 bytes of MAC, and all but the CAAM one add an 8-byte
header as well, so a 256-bit key gives a 48-byte blob from CAAM and a 56-byte
one from the others.

Four back ends
~~~~~~~~~~~~~~

Which hardware does the work depends on the part, and the command's behaviour
differs with it:

* **CAAM**, on i.MX6, i.MX7 and i.MX7ULP. U-Boot drives the CAAM job ring
  itself. The blob is written to memory and nothing is printed.
* **OP-TEE**, on i.MX8M. U-Boot asks a pseudo trusted application in OP-TEE
  through the TEE uclass, passing the two buffers as shared memory. Nothing is
  printed on success, and each step of the TEE conversation reports its own
  failure.
* **SECO**, on i.MX8. U-Boot gives the security controller permission to reach
  the two memory regions, asks it to generate the blob, and takes the
  permission away again. This back end **prints the blob** as hex after making
  it, under a 'DEK Blob' heading.
* **ELE**, on i.MX8ULP and i.MX9. U-Boot builds a key header in front of the
  key, moving the key up in memory to make room for it, and asks the EdgeLock
  Secure Enclave. Nothing is printed on success.

The ELE back end is the one to watch when writing a script: it rewrites the
input buffer, so the key at *src* is not where it was once the command has
run, and *src* needs eight bytes of slack in front of nothing important.

A key length which is not 128, 192 or 256 is rejected, but the message saying
so is a debug() one, so on a normal build the command fails silently.

Example
-------

The output is derived from the code rather than captured, since no i.MX board
is in reach of the test lab.

This makes a blob from a 256-bit DEK on an i.MX6 or i.MX8M board, and writes
it to a file for the signing tool to append to the image::

    => fatload mmc 1:1 0x80800000 dek.bin
    32 bytes read in 8 ms (3.9 KiB/s)
    => dek_blob 0x80800000 0x80801000 256
    => fatwrite mmc 1:1 0x80801000 dek_blob.bin 30
    48 bytes written in 11 ms (4.3 KiB/s)

On i.MX8 the same command prints the blob as well::

    => dek_blob 0x80800000 0x80801000 256
    DEK Blob
    0081005500670020D3A1B6F5C04E2D7B98F1A35C6E0D4927B8C3F501A6D24E8B93C7150AF2E6B8D4

Configuration
-------------

The command is available if CONFIG_CMD_DEKBLOB=y, which CONFIG_IMX_HAB implies
where the part has CAAM. The back end follows the SoC:
CONFIG_IMX_CAAM_DEK_ENCAP on i.MX6,
i.MX7 and i.MX7ULP, CONFIG_IMX_OPTEE_DEK_ENCAP on i.MX8M,
CONFIG_IMX_SECO_DEK_ENCAP on i.MX8 and CONFIG_IMX_ELE_DEK_ENCAP on i.MX8ULP
and i.MX9. The OP-TEE back end selects CONFIG_TEE and CONFIG_OPTEE with it.

With CONFIG_CMD_DEKBLOB=y and no back end selected, the file provides no
encapsulation function and does not build, so the option is never useful on a
part which is none of those.

Return value
------------

The return value $? is 0 (true) when the blob has been written, and 1 (false)
when the key length is not one of the three allowed, when either address
cannot be mapped, or when the CAAM, OP-TEE, SECO or ELE request fails. Giving
other than three arguments shows the usage message, which also gives 1.

See also
--------

* :doc:`blob<../blob>` for the generic CAAM blob commands, which encapsulate
  and decapsulate arbitrary data rather than a boot DEK
* :doc:`fuse<../fuse>` for the fuses holding the key this blob is tied to
* :doc:`mfgprot<mfgprot>` for the other CAAM command used in the factory,
  which proves a board's identity rather than wrapping a key
* :doc:`set_priblob_bitfield<set_priblob_bitfield>` for stopping CAAM making
  any further blob, once this one has been made

The notes under doc/imx/habv4 describe how the blob fits into an encrypted
boot image, and carry the signing scripts which append it.
