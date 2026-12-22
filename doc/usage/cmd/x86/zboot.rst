.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: zboot (command)

zboot command
=============

Synopsis
--------

::

    zboot [addr [size [initrd_addr [initrd_size [setup [cmdline]]]]]]
    zboot start [addr [size [initrd_addr [initrd_size [setup [cmdline]]]]]]
    zboot load
    zboot setup
    zboot info
    zboot go
    zboot dump [setup]

Description
-----------

The zboot command boots an x86 bzImage, the format in which Linux is normally
shipped for that architecture. A bzImage holds a 'setup' block describing the
kernel, followed by the compressed kernel itself. The command unpacks the
first, fills in the parts of it which a boot loader is expected to provide,
and then enters the second. It is available on x86 only.

Given its arguments directly, with no sub-command, the command does the whole
boot. The sub-commands break the same sequence into its steps, so that each can
be examined before the next is run. They share one set of arguments, kept from
one command to the next, so *zboot start* must come first.

addr
    address of the bzImage. With no address given, the value of the *fileaddr*
    environment variable is used, which U-Boot sets to the address of the last
    file it loaded.

size
    size of the bzImage in bytes. This is used only with a kernel too old to
    record its own size (boot protocol before 2.04), so 0, or a '-' standing in
    for it, is the normal value.

initrd_addr
    address of the initial RAM disk, or 0 if there is none

initrd_size
    size of the initial RAM disk in bytes

setup
    address of the setup block, where the image has already been unpacked and
    the block is not at *addr*. With this given, *addr* is taken to be the
    address of the kernel itself rather than of a bzImage to unpack.

cmdline
    name of an environment variable holding the kernel command line, to be used
    in place of the one U-Boot builds

The sub-commands are:

start
    record the arguments above, without doing anything else

load
    unpack the setup block to 0x90000 and copy the kernel to its load address,
    0x100000 for a bzImage. The two addresses are written to the *zbootbase*
    and *zbootaddr* environment variables.

setup
    fill in the setup block: the E820 memory map, the initial RAM disk, the
    kernel command line, the device tree named by *fdtaddr* and the video mode.
    The command line is taken from *bootargs*, with a *console=* argument added
    in front of it when *stdout* is just *serial*.

info
    show the kernel's load address and the address of the setup block

go
    disable interrupts and enter the kernel. This does not return.

dump
    show the setup block, either the one *zboot load* produced or the one at
    the address given

Example
-------

This boots a kernel at 0x1000000 and an initial RAM disk at 0x4000000, both
read from a disk beforehand with the :doc:`load<../load>` command::

    => setenv bootargs root=/dev/vda1 ro
    => zboot 1000000 - 4000000 2480000
    Valid Boot Flag
    Magic signature found
    Linux kernel version 6.8.0-45-generic (buildd@lcy02-amd64-115) #45-Ubuntu SMP PREEMPT_DYNAMIC
    Building boot_params at 90000
    Loading bzImage at address 100000 (11182592 bytes)
    Initial RAM disk at linear address 4000000, size 2480000 (38273024 bytes)
    Kernel command line: "root=/dev/vda1 ro"
    Kernel loaded at 00100000, setup_base=0000000000090000

    Starting kernel ...

The sub-commands do the same thing one step at a time, stopping short of
entering the kernel::

    => zboot start 1000000 - 4000000 2480000
    => zboot load
    Valid Boot Flag
    Magic signature found
    Linux kernel version 6.8.0-45-generic (buildd@lcy02-amd64-115) #45-Ubuntu SMP PREEMPT_DYNAMIC
    Building boot_params at 90000
    Loading bzImage at address 100000 (11182592 bytes)
    => zboot setup
    Initial RAM disk at linear address 4000000, size 2480000 (38273024 bytes)
    Kernel command line: "root=/dev/vda1 ro"
    => zboot info
    Kernel loaded at 00100000, setup_base=0000000000090000

The setup block can then be examined::

    => zboot dump
    Setup located at 0000000000090000:

    ACPI RSDP addr      : 6b5e000
    E820: 6 entries
            Addr        Size  Type
               0       a0000  RAM
           a0000      100000  Reserved
          1a0000     69bd000  RAM
         6b5d000       80000  ACPI
         6bdd000     1423000  RAM
        e0000000    10000000  Reserved
    Setup sectors       : 22
    Root flags          : 1
    Sys size            : aaa20
    ...
    Command line ptr    : 99000
       root=/dev/vda1 ro
    ...

A sub-command run out of order says so::

    => zboot setup
    base is not set: use 'zboot load' first

Return value
------------

The return value $? is 0 if the command succeeds and 1 if it fails. It fails if
the image has no boot flag, if the kernel is too large for its load address, if
the command line cannot be built, or if *zboot setup* or *zboot dump* is run
before the setup block exists. A *zboot go* which returns at all has failed,
since a kernel does not come back.

See also
--------

* :doc:`bootm<../bootm>` for booting a kernel wrapped in a FIT or legacy image,
  which carries its own load address and compression type
* :doc:`booti<../booti>` for booting a bare Linux Image on other architectures
* :doc:`bootz<../bootz>` for booting the Arm zImage, a different format with a
  similar name
* :doc:`bootefi<../bootefi>` for booting a kernel through the UEFI sub-system,
  which is the modern way to boot x86
* :doc:`qfw<../qfw>` for loading a kernel and an initial RAM disk which QEMU
  was given on its own command line, ready for this command
* :doc:`load<../load>` for reading the bzImage and the initial RAM disk into
  memory in the first place
