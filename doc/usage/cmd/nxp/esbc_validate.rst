.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: esbc_validate (command)

esbc_validate command
=====================

Synopsis
--------

::

    esbc_validate <hdr_addr> [<hash_val>]

Description
-----------

The esbc_validate command checks the RSA signature on an image which has
already been loaded into memory, using the Embedded Secure Boot (ESBC)
header in front of it. It is the manual form of the check which the chain of
trust applies to U-Boot itself, so a boot script can validate the kernel,
the devicetree and anything else it is about to use.

The header carries the public key, the signature, and the address and length
of the image it covers, so only the header's address is needed. The image is
not moved or started; the command reports whether it is genuine and sets the
'img_addr' environment variable to the address the header gives, whether the
check succeeds or fails. A boot script which validates an image therefore
reads that variable to find it.

The key in the header is trusted only if its SHA-256 hash matches the Super
Root Key hash in the Security Fuse Processor (SFP), which is programmed when
the board is secured. Passing *hash_val* checks the key against that hash
instead, which is how an image signed with a key pair other than the one in
the fuses is validated.

hdr_addr
    address of the ESBC header, in hex

hash_val
    SHA-256 hash of the public key the image is signed with, as 64 hex
    characters with an optional '0x' prefix. Without it the hash in the SFP
    is used.

What a failure does depends on how the board is fused. On a board which is
not in secure boot mode the command reports the error and returns. On a
secured board the Security Monitor is moved to soft-fail or non-secure
state, and with the Intent To Secure (ITS) fuse blown the board is reset, or
put in a spin loop if the reset does not take effect.

Example
-------

This validates a kernel image loaded at 0xa0000000, whose header is at
0x80000000, on an LS1046A QDS board::

    => esbc_validate 0x80000000
    esbc_validate command successful
    => print img_addr
    img_addr=a0000000

A header whose contents do not make sense is reported with the error code
and its meaning, here on a board which is not yet secured::

    => esbc_validate 0x81000000
    ERROR :: 4 :: Wrong barker code in header

Configuration
-------------

The command is only available if CONFIG_NXP_ESBC=y and
CONFIG_CMD_ESBC_VALIDATE=y.

Return value
------------

The return value $? is set to 0 (true) if the image is genuine, and to 1
(false) if any of the checks fails. With no arguments the usage message is
shown and the return value $? is set to 1 (false).

See also
--------

* :doc:`esbc_halt<esbc_halt>` for stopping the core where this command
  refuses an image and the board is not fused to reset itself
* :doc:`hab_auth_img<../imx/hab_auth_img>` for the same job on an i.MX board,
  where the boot ROM implements HABv4
* :doc:`ahab_status<../imx/ahab_status>` for the secure-boot state on i.MX8 and
  later, whose enclave checks images in place of a command like this one
* :doc:`vab<../socfpga/vab>` for the same job on an Altera SoCFPGA board,
  where the Secure Device Manager checks the image

doc/README.esbc_validate describes the header format and the key-revocation
and key-extension features, and doc/SPL/README.spl-secure-boot describes the
chain of trust this command continues.
