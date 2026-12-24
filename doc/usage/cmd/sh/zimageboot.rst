.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zimageboot (command)

zimageboot command
==================

Synopsis
--------

::

    zimageboot <zimage_addr> <zero_page_addr>

Description
-----------

The zimageboot command starts a Linux zImage on an SH board. Both
arguments are hexadecimal addresses in RAM: the first is the entry point of
the self-extracting kernel image, which is where the image has been loaded,
and the second is where the kernel's zero page — the empty_zero_page the SH
kernel reads its parameters from — is to be built.

The command clears the first 4KB at the zero-page address and copies the
bootargs environment variable into it at offset 0x100, which is where the
SH kernel looks for its command line. It then disables interrupts and calls
the entry point, so it does not return.

The zero page has to sit in RAM clear of U-Boot itself and of the image,
and the kernel decompresses itself over a region of its own, so the two
addresses are a property of the board and of how the kernel is configured.
Nothing else in the zero page is filled in, so an initial ramdisk cannot be
passed this way: the fields for it are left zero.

Example
-------

Load a kernel over TFTP on an R2D-Plus, whose RAM starts at 0x8c000000,
build the zero page below the image and start it::

    => setenv bootargs 'console=ttySC0,115200 root=/dev/nfs ip=dhcp'
    => tftpboot 0x8e000000 zImage
    ...
    => zimageboot 0x8e000000 0x8c210000

The command prints nothing of its own, so the next output is the kernel's
own 'Uncompressing Linux...' message.

Given fewer than two addresses the command shows its usage message, which
says only what the command is for, since the command carries no long help::

    => zimageboot 0x8e000000
    zimageboot - Boot zImage for Renesas SH

    Usage:
    zimageboot

Configuration
-------------

The command is available if CONFIG_CMD_SH_ZIMAGEBOOT=y, which is the
default on an SH board.

Return value
------------

The command does not return when the kernel starts. Where it is given
fewer than two arguments it shows the usage message and the return value $?
is set to 1; note that interrupts are disabled before the arguments are
looked at, so they stay off in that case.

See also
--------

* :doc:`bootz<../bootz>` for booting a zImage on an Arm board, which takes the
  devicetree in place of a zero page
* :doc:`bootm<../bootm>` for booting a kernel held in a U-Boot image, which
  carries its own load address and entry point
