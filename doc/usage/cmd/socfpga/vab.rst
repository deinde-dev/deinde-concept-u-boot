.. SPDX-License-Identifier: GPL-2.0-or-later

.. index::
   single: vab (command)

vab command
===========

Synopsis
--------

::

    vab <addr> <len>

Description
-----------

The vab command asks the Secure Device Manager (SDM) of an Altera SoCFPGA to
authenticate an image held in memory, under the Vendor Authorized Boot (VAB)
scheme. The signing tool appends a certificate and a signature block to the
image it signs, and the SDM checks that block against the vendor public key
which the device's fuses name.

addr
    Address of the image in memory, in hex.

len
    Length of the image in bytes, in hex, counting the certificate appended
    to it. The size of the image on its own is worked out from the
    certificate and is what the command reports.

The checks are made in this order:

* the last four bytes of the blob give the size of the certificate, and the
  bytes that size names must start with the SDM certificate magic number. An
  image with no certificate is reported with 'VAB certificate not found in
  image!'
* the size of the image without the certificate must be a multiple of four
  bytes
* the SHA-384 of the image must match the hash held in the certificate,
  which is reported with 'SHA384 not match!' if it does not

The certificate is then copied into the first block of memory, which is all
the firmware below U-Boot can reach, and sent to the SDM: through the mailbox
where U-Boot drives it directly, or through an SMC call where U-Boot runs
above ATF. An SDM which reports itself busy is retried twenty times at 50ms
intervals.

A device which is still open has nothing signed on it, so the SDM refuses the
command under its security settings. That is not treated as a failure: the
image is reported as bypassed and the command succeeds, which keeps a signed
image usable on a development board.

With CONFIG_SOCFPGA_SECURE_VAB_AUTH every image loaded from a FIT goes
through the same function as part of
:doc:`bootm<../bootm>`, through board_fit_image_post_process(), and a board
whose image fails to authenticate hangs rather than carrying on. This command
is the way to check an image by hand, on a board where that is set up and the
image has not been booted yet.

Example
-------

The output below is derived from the code rather than captured, since none of
these boards can be run in a test environment.

Read a signed FIT into memory on an Agilex board and authenticate it. The
length given to the command is the whole file, and the size reported back is
the image without its 1024-byte certificate::

    => load mmc 0:1 0x2000000 kernel.itb
    9437184 bytes read in 412 ms (21.8 MiB/s)
    => vab 0x2000000 0x900000
    Image Authentication passed at address 0x0000000002000000 (9436160 bytes)

On a device which has not been closed, the SDM declines to check the
certificate and the image is taken as it is::

    => vab 0x2000000 0x900000
    Image Authentication bypassed at address 0x0000000002000000 (9436160 bytes)

An image which carries no certificate is refused before the SDM is asked
anything::

    => vab 0x2000000 0x900000
    VAB certificate not found in image!

So is one whose contents do not match the hash the certificate holds::

    => vab 0x2000000 0x900000
    SHA384 not match!

A closed device whose fuses do not name the key the image is signed with
reports the refusal from the SDM::

    => vab 0x2000000 0x900000
    VAB certificate authentication failed in SDM

Configuration
-------------

The command is only available if CONFIG_SOCFPGA_SECURE_VAB_AUTH=y. That
symbol depends on CONFIG_ARCH_SOCFPGA_AGILEX, CONFIG_ARCH_SOCFPGA_AGILEX5 or
CONFIG_ARCH_SOCFPGA_N5X, so only the SoCFPGA families with an SDM can have
it, and it is set in socfpga_agilex_vab_defconfig,
socfpga_agilex5_vab_defconfig and socfpga_n5x_vab_defconfig.

Return value
------------

The return value $? is set to 0 (true) if the image authenticates, and also
where the SDM bypasses the check on a device which is still open.

It is set to 1 (false) if the image has no certificate, if its size is not a
multiple of four bytes, if the SHA-384 does not match, if there is no memory
to copy the certificate into, or if the SDM refuses the certificate, does not
support the command or stays busy for the whole retry period. With fewer than
two arguments the usage message is shown.

See also
--------

* :doc:`hab_auth_img<../imx/hab_auth_img>` for the same job on an i.MX board,
  where the boot ROM checks the image instead
* :doc:`iminfo<../iminfo>` for the header of the image this command
  authenticates
* :doc:`bootm<../bootm>` for booting a FIT, which authenticates each image it
  loads on a board with VAB enabled
* :doc:`esbc_validate<../nxp/esbc_validate>` for the same job on an NXP QorIQ
  or Layerscape board, where the SEC block checks the signature
