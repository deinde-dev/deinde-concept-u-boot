.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ebtupdate (command)

ebtupdate command
=================

Synopsis
--------

::

    ebtupdate <bct> <ebt> <size>

Description
-----------

The ebtupdate command is used to self-update the bootloader on Tegra 2,
Tegra 3 and Tegra K1 production devices which have been re-crypted.

Updating U-Boot from within U-Boot is complex, or even impossible, on a
production device, since the boot ROM accepts only a BCT and a bootloader
signed with the device's own key, and encrypted with it where the device is
in secure mode. The re-crypt tool prepares both images on a host for the
first installation — see :doc:`../../../board/htc/endeavoru` for an example —
and this command does the same work on the device, using its AES engine, so
that a later update needs no host tool.

The command encrypts the new bootloader and decrypts, patches and
re-encrypts the BCT (boot configuration table) in situ, writing the
bootloader's hash, entry point, load address and length into it. The BCT and
the bootloader can then be written to their respective places, as the example
below shows.

All three arguments are required and each is read as a hexadecimal number.

bct
    address of the BCT block pre-loaded into RAM

ebt
    address of the bootloader pre-loaded into RAM

size
    size of the pre-loaded bootloader in bytes

The bootloader is signed, and where the device is in secure mode encrypted,
in place, so both regions are modified. The command itself prints nothing,
whether it succeeds or fails.

Example
-------

This shows updating the bootloader on an LG Optimus Vu (the x3_t30 board):

::

    => mmc dev 0 1
    switch to partitions #1, OK
    mmc0(part 1) is current device
    => mmc read $kernel_addr_r 0 $boot_block_size
    MMC read: dev # 0, block # 0, count 4096 ... 4096 blocks read: OK
    => load mmc 0:1 $ramdisk_addr_r $bootloader_file
    684783 bytes read in 44 ms (14.8 MiB/s)
    => size mmc 0:1 $bootloader_file
    => ebtupdate $kernel_addr_r $ramdisk_addr_r $filesize
    => mmc dev 0 1
    switch to partitions #1, OK
    mmc0(part 1) is current device
    => mmc write $kernel_addr_r 0 $boot_block_size
    MMC write: dev # 0, block # 0, count 4096 ... 4096 blocks written: OK
    => mmc dev 0 2
    switch to partitions #2, OK
    mmc0(part 2) is current device
    => mmc write $ramdisk_addr_r 0 $boot_block_size
    MMC write: dev # 0, block # 0, count 4096 ... 4096 blocks written: OK

Configuration
-------------

The command is only available if CONFIG_CMD_EBTUPDATE=y, which needs
CONFIG_TEGRA20, CONFIG_TEGRA30 or CONFIG_TEGRA124, and which selects the
Tegra AES engine with CONFIG_TEGRA_CRYPTO. Each of the three SoCs has its
own version of the command, since the BCT layout differs.

Return value
------------

The return value $? is set to 0 (true) if the BCT and the bootloader are
patched. It is set to 1 (false) if the AES engine is missing or any of the
signing, encryption or decryption steps fails. With fewer than three
arguments the command shows its usage message and $? is set to 1.

See also
--------

* :doc:`mmc<../mmc>` for reading the BCT out of the boot partitions and writing
  it and the bootloader back
* :doc:`load<../load>` for reading the new bootloader into RAM
* :doc:`size<../size>` for the size of the bootloader file, which this command
  takes as its third argument
* :doc:`enterrcm<enterrcm>` for handing a Tegra device to the boot ROM
  instead, so that the bootloader can be written over USB
