.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: bootoctlinux (command)

bootoctlinux command
====================

Synopsis
--------

::

    bootoctlinux [elf_address] [coremask=mask | numcores=count]
                 [skipcores=count] [nodemask=mask] [namedblock=name]
                 [console_uart=n] [debug] [forceboot] [endbootargs]
                 [app_args ...]

Description
-----------

The bootoctlinux command starts a Linux kernel on the cores of a Marvell
(formerly Cavium) Octeon part. The kernel is an ELF image held in memory,
which the command loads to the addresses in its section headers before
taking the cores out of reset and sending each of the secondary ones a
non-maskable interrupt, so that they enter the kernel as well.

The command passes a boot descriptor to the kernel in the form the Octeon
simple executive expects, holding the coremask, the amount of DRAM, the
core and DRAM clock rates and the address of the devicetree.

elf_address
    Address of the ELF image. It is recognised as an address only if it
    looks like a hexadecimal number, so an option may be given in its
    place; where it is left out, or given as 0, the command uses
    CONFIG_SYS_LOAD_ADDR. If the image is not an ELF one the command
    reports that it is booting a binary image instead and enters it at
    that address, which is how a vmlinux.bin can be started.

coremask=mask
    Hexadecimal mask of the cores to run on, defaulting to core 0 alone.
    Several nodes are given as a comma-separated list, one mask per node.

numcores=count
    Number of cores to run on, in place of a mask. Giving both prints a
    warning and uses the mask.

skipcores=count
    Number of cores to leave out, counting from core 0, when numcores
    chooses which to use. It means nothing on its own.

nodemask=mask
    Hexadecimal mask of the nodes to run on. The command works out the
    nodes from the coremask where this is not given.

namedblock=name
    Named bootmem block to load the kernel into.

console_uart=n
    Console UART for the kernel to use: 1 selects uart1, 0 the default
    uart0.

debug
    Set the debug flag in the boot descriptor, which the kernel reads.
    The command reports this with 'setting debug flag!'.

forceboot
    Boot even where core 0 is not in the coremask.

endbootargs
    Stop interpreting arguments. Everything after it is passed to the
    kernel; without it the kernel is given the whole command line.

An argument which is none of these is ignored, so a mistyped option is
quietly passed to the kernel rather than refused.

The coremask is checked against the cores the part actually has, which the
fuses report, and is then narrowed to the cores the coremask_override
environment variable allows. That variable is the way to keep a faulty core
out of use on every boot without changing the command line.

Example
-------

Load a kernel over TFTP and start it on the first four cores, passing the
console and root device to the kernel rather than to the command::

    => tftpboot $loadaddr vmlinux.64
    ...
    => bootoctlinux $loadaddr coremask=0xf endbootargs console=ttyS0,115200 root=/dev/sda1

The command prints nothing of its own before Linux starts, so the next
output is the kernel's own banner. Asking for a core which the part does not
have reports what is available::

    => bootoctlinux $loadaddr coremask=0xffff
    ERROR: Can't boot cores that don't exist!
    Available coremask:
     0xf

Configuration
-------------

The command is built for every Octeon board, from arch/mips/mach-octeon,
and has no CONFIG option of its own.

Return value
------------

The command does not return when the kernel starts. The return value $? is
1 when the coremask names cores which do not exist, when the free memory
list cannot be set up or when the NMI handler the secondary cores need
cannot be installed, and 0 when the coremask_override variable leaves no
core to boot, which the command reports as having nothing to do.

See also
--------

* :doc:`bootelf<../bootelf>` for starting an ELF image on the main core
  alone, with no boot descriptor and no secondary cores
* :doc:`bootm<../bootm>` for booting a kernel held in a U-Boot image, which
  carries its own load address and entry point
