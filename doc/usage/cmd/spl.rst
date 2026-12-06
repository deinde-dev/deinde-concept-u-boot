.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: spl (command)

spl command
===========

Synopsis
--------

::

    spl export fdt [<kernel_addr> [<initrd_addr> [<fdt_addr>]]]

Description
-----------

The *spl* command prepares the information which an SPL needs to boot an
Operating System on its own, without U-Boot proper. That mode of booting is
called Falcon mode and is described in :doc:`/develop/falcon`.

Only the *export* sub-command exists, and *fdt* is the only thing it can
export: the devicetree which the kernel is to be given, with the fix-ups
U-Boot normally applies at boot time already in it. The SPL can then pass
that devicetree to the kernel without having to apply them itself.

kernel_addr
    address of the kernel image. The kernel is loaded to its own load
    address as part of the export, but it is not started.

initrd_addr
    address of the initial RAM disk. Use a hyphen '-' where a devicetree
    address is needed but there is no initial RAM disk.

fdt_addr
    address of the devicetree. This may be left out where the kernel image
    is a FIT which carries its own devicetree.

The command does the same work as :doc:`bootm<bootm>` up to the point where the
kernel would be entered, by running the *start*, *loados*, *ramdisk*, *fdt*,
*cmdline*, *bdt* and *prep* sub-commands of that command in turn. Only the
result of *prep* decides whether the export has worked, so the *cmdline* and
*bdt* sub-commands report::

    subcommand failed (err=-38)

on any architecture which does not implement them, Arm and sandbox among
them. That is expected and the export still completes.

The command writes nothing to a storage medium. It reports the address of the
prepared devicetree and also sets two environment variables, so that a script
can write it out:

fdtargsaddr
    address of the prepared devicetree

fdtargslen
    length of the prepared devicetree, which is rounded up to a whole number
    of pages

Where the devicetree is longer than CONFIG_CMD_SPL_WRITE_SIZE, the space set
aside for it on the boot medium, the command says so::

    WARN: FDT size > CMD_SPL_WRITE_SIZE

Example
-------

This is the log of an am335x_evm board exporting a devicetree for the SPL to
pass to the kernel, with the kernel and the devicetree read from a FAT
partition on an SD card::

    => load mmc 0:1 ${loadaddr} uImage
    4725824 bytes read in 303 ms (14.9 MiB/s)
    => load mmc 0:1 ${fdtaddr} am335x-evm.dtb
    57344 bytes read in 8 ms (6.8 MiB/s)
    => run mmcargs
    => spl export fdt ${loadaddr} - ${fdtaddr}
    ## Booting kernel from Legacy Image at 82000000 ...
       Image Name:   Linux-6.6.32
       Created:      2026-06-12  11:18:04 UTC
       Image Type:   ARM Linux Kernel Image (uncompressed)
       Data Size:    4725760 Bytes = 4.5 MiB
       Load Address: 80008000
       Entry Point:  80008000
       Verifying Checksum ... OK
    ## Flattened Device Tree blob at 88000000
       Booting using the fdt blob at 0x88000000
    Working FDT set to 88000000
       Loading Kernel Image to 80008000
       Loading Device Tree to 8ffef000, end 8fffffff ... OK
    Working FDT set to 8ffef000
    subcommand failed (err=-38)
    subcommand failed (err=-38)
       Loading Device Tree to 8ffdb000, end 8ffeefff ... OK
    Working FDT set to 8ffdb000
    Argument image is now in RAM: 0x8ffdb000
    => printenv fdtargsaddr fdtargslen
    fdtargsaddr=8ffdb000
    fdtargslen=f000
    => fatwrite mmc 0:1 ${fdtargsaddr} args ${fdtargslen}

The devicetree is relocated twice, once by the *fdt* sub-command and once by
*prep*, so the address which the command reports is not the one the first
relocation gives.

Configuration
-------------

The command is only available if CONFIG_CMD_SPL=y, which needs an SPL to be
built. CONFIG_CMD_SPL_WRITE_SIZE gives the size of the area set aside for the
exported devicetree on the boot medium.

Return value
------------

The return value $? is 0 (true) where the devicetree is exported and 1
(false) where any of this fails: an argument which is not understood, an
image which cannot be booted, or an image with no devicetree in it.

See also
--------

* :doc:`/develop/falcon` for what an SPL does with the exported devicetree
* :doc:`bootm<bootm>` for booting the same image from U-Boot proper, which is
  what this command stops short of doing
* :doc:`fdt<fdt>` for examining the exported devicetree before it is written
  out
* :doc:`load<load>` for reading the kernel image and the devicetree into
  memory in the first place
* :doc:`nand<nand>` and :doc:`mmc<mmc>` for writing the exported devicetree to
  the boot medium
