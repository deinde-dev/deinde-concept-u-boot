.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hab_auth_img (command)

hab_auth_img command
====================

Synopsis
--------

::

    hab_auth_img <addr> <length> [<ivt_offset>]

Description
-----------

The hab_auth_img command asks the High Assurance Boot (HABv4) engine in the
boot ROM of an i.MX SoC to authenticate an image which is already in memory.
The boot ROM authenticates U-Boot itself; this command is how U-Boot has the
same engine authenticate what it loads next, such as a kernel or a device
tree, and how the signing of such an image is troubleshot.

The image must already carry an Image Vector Table (IVT) and a Command
Sequence File (CSF) appended by NXP's Code Signing Tool, and it must be loaded
at the address the IVT names in its *self* field: HAB compares the two, so
authenticating at any other address fails.

Before calling the ROM the command checks the image itself, which is where
most signing mistakes are caught. It rejects an image whose start address is
not aligned to four bytes, whose IVT header has the wrong magic, length or
version, whose IVT reserved fields are not zero, whose IVT names a DCD
pointer, or whose CSF pointer is NULL, lies outside the image, or holds a
command HABv4 has deprecated. Each of these prints its own message.

The command then reports the HAB status and events, exactly as
:doc:`hab_status<hab_status>` does, whether or not authentication succeeded.

addr
    address in memory of the start of the image, in hex

length
    length of the image including the IVT and the CSF, in hex

ivt_offset
    offset of the IVT from the start of the image, in hex. Where it is left
    out the command works it out from the image: for a legacy or FIT image it
    is the image size rounded up to the next 4KB boundary, and for anything
    else it is zero.

Example
-------

This authenticates a signed kernel image of 0x400000 bytes loaded at
0x80800000, whose IVT sits at the end of the padded image::

    => hab_auth_img 0x80800000 0x401020 0x400000

    Authenticate image from DDR location 0x80800000...

    Secure boot enabled

    HAB Configuration: 0xcc, HAB State: 0x99
    No HAB Events Found!

This shows an image whose CSF has not been attached::

    => hab_auth_img 0x80800000 0x401020 0x400000

    Authenticate image from DDR location 0x80800000...
    Error: CSF pointer is NULL

Configuration
-------------

The command is only available if CONFIG_IMX_HAB=y.

Return value
------------

The return value $? is set to 0 (true) if the image authenticates, and also on
a device which is still open, since nothing has been signed there yet. It is
set to 1 (false) if the image fails any of the checks above or the boot ROM
refuses it. With fewer than two arguments the usage message is shown.

See also
--------

* :doc:`hab_auth_img_or_fail<hab_auth_img_or_fail>` for authenticating an
  image and handing a closed device back to the boot ROM if it is refused
* :doc:`hab_status<hab_status>` for the status and events this command reports
* :doc:`fuse<../fuse>` for the SEC_CONFIG fuse which decides whether an image
  really has to authenticate
* :doc:`vab<../socfpga/vab>` for the same job on an Altera SoCFPGA board,
  where the Secure Device Manager checks the image
* :doc:`esbc_validate<../nxp/esbc_validate>` for the same job on an NXP QorIQ
  or Layerscape board, where the SEC block checks the signature

doc/imx/habv4/ holds the guides for signing an image and for attaching a CSF
to an additional image.
