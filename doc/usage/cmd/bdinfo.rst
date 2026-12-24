.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2023, Heinrich Schuchardt <heinrich.schuchardt@canonical.com>

.. index::
   single: bdinfo (command)

bdinfo command
==============

Synopsis
--------

::

    bdinfo
    bdinfo -a
    bdinfo -e
    bdinfo -m

Description
-----------

The *bdinfo* command prints information about the board.

``bdinfo -a`` command is an alias of the ``bdinfo`` command and prints all
information about the board.

``bdinfo -e`` command prints network-related information about the board.

``bdinfo -m`` command prints the DRAM-related information about the board.

Example
-------

The fields shown depend on the architecture and on which features are
enabled, so a board shows more or fewer lines than this sandbox run:

::

    => bdinfo
    boot_params = 0x0000000000000000
    DRAM bank   = 0x0000000000000000
    -> start    = 0x0000000000000000
    -> size     = 0x0000000010000000
    flashstart  = 0x0000000000000000
    flashsize   = 0x0000000000000000
    flashoffset = 0x0000000000000000
    baudrate    = 115200 bps
    relocaddr   = 0x000000000e5bf000
    reloc off   = 0x00005e5ee5b2b000
    Build       = 64-bit
    current eth = eth@10002000
    ethaddr     = 02:00:11:22:33:44
    IP addr     = 192.0.2.1
    fdt_blob    = 0x00000000065ad2b0
    Video       = lcd active
    FB base     = 0x000000001f001000
    FB copy     = 0x000000001f7ea000
     copy size  = 0x0000000000000000
    FB size     = 1366x768x16
    pager       = 0
    flags       = 0x0000000009815383
    lmb_dump_all:
     memory.count = 0x1
     memory[0]	[0x0-0xfffffff], 0x10000000 bytes, flags: none
     reserved.count = 0x3
     reserved[0]	[0x100000-0x101fff], 0x2000 bytes, flags: no-map
     reserved[1]	[0x555d000-0x556afff], 0xe000 bytes, flags: no-notify, no-overwrite
     reserved[2]	[0x556bff0-0xfffffff], 0xaa94010 bytes, flags: no-overwrite
    devicetree  = board
    serial      = sandbox_serial
     addr       = 0x00000000badacce5
     width      = 0x0000000000000001
     shift      = 0x0000000000000000
     offset     = 0x0000000000000000
     clock      = 0x00000000001c2000
    stack ptr   = 0x00007ffdec378ba8
    ram_top ptr = 0x0000000010000000
    malloc base = 0x00000000065bd000

``bdinfo -a`` prints exactly the same thing.

The ``-e`` and ``-m`` options each pick out one part of it:

::

    => bdinfo -e
    current eth = eth@10002000
    ethaddr     = 02:00:11:22:33:44
    IP addr     = 192.0.2.1
    => bdinfo -m
    DRAM bank   = 0x0000000000000000
    -> start    = 0x0000000000000000
    -> size     = 0x0000000010000000

boot_params
    address of the memory area for boot parameters

DRAM bank
    index, start address and size of a memory bank, one group of three
    lines per bank which has a size

flashstart, flashsize, flashoffset
    start address, size and environment offset of the parallel NOR flash

baudrate
    baud rate of the serial console

relocaddr
    address to which U-Boot has relocated itself

reloc off
    relocation offset, difference between *relocaddr* and the text base

Build
    bitness of the system

current eth
    name of the active network device

    Only shown if CONFIG_NET=y.

ethaddr
    MAC address of the active network device, or '(not set)' if it has
    none. The name is *ethaddr* for the first device and *eth<n>addr* for
    the others.

    Only shown if CONFIG_NET=y.

IP addr
    network address, value of the environment variable *ipaddr*

    Only shown if CONFIG_NET=y.

fdt_blob
    address of U-Boot's own device tree, NULL if none

Video
    name of each video device and whether it is active, followed by the
    frame buffer address (*FB base*), the copy frame buffer and its size
    where the device has one (*FB copy* and *copy size*) and the
    resolution and depth (*FB size*)

    Only shown if CONFIG_VIDEO=y.

pager
    number of lines the console pager shows at a time, 0 if paging is off

    Only shown if CONFIG_CONSOLE_PAGER=y.

multi_dtb_fit
    address of the FIT holding the devicetrees to choose from

    Only shown if CONFIG_MULTI_DTB_FIT=y.

flags
    global-data flags, the ``GD_FLG_*`` values declared in
    ``include/asm-generic/global_data.h``

lmb_dump_all
    available memory and memory reservations

    Only shown if CONFIG_LMB=y.

devicetree
    source of the device-tree

    Only shown if CONFIG_OF_REAL=y.

serial
    name of the console serial device, followed by the address, width,
    shift and offset of its registers and its input clock

    Only shown if CONFIG_DM_SERIAL=y.

stack ptr
    address of a local variable in the command, so roughly the current
    stack pointer

    Only shown if CONFIG_CMD_BDINFO_EXTRA=y.

ram_top ptr
    top of the memory U-Boot uses

    Only shown if CONFIG_CMD_BDINFO_EXTRA=y.

malloc base
    start of the main malloc heap

    Only shown if CONFIG_CMD_BDINFO_EXTRA=y.

The remaining fields come from the architecture, so each is shown on one
architecture only:

arch_number
    unique id for the board

TLB addr
    address of the translation lookaside buffer

irq_sp
    address of the IRQ stack pointer

sp start
    initial stack pointer address

Early malloc usage
    amount of memory used in the early malloc memory and its maximum size
    as defined by CONFIG_SYS_MALLOC_F_LEN

Return value
------------

The return value $? is 0 (true) if the board information is shown. It is
1 (false) if an unknown option or any other argument is given, in which
case the command shows its usage message.

Configuration
-------------

The bdinfo command is available if CONFIG_CMD_BDI=y, which selects
CONFIG_GETOPT for the option parsing.

The ``-e`` option is only available if CONFIG_NET=y.

The last three fields of the full listing are shown only if
CONFIG_CMD_BDINFO_EXTRA=y.

See also
--------

* :doc:`ufetch<ufetch>` for a short summary of the same board, rather than
  every field of it
* :doc:`version<version>` for which U-Boot this is and what built it
* :doc:`cpu<cpu>` for the CPUs in more detail
* :doc:`meminfo<meminfo>` for what the memory is being used for
* :doc:`malloc<malloc>` for the main malloc heap, rather than the early pool
  shown here
* :doc:`fdt<fdt>` for the contents of the control device tree whose address is
  shown here
* :doc:`flinfo<flinfo>` for the flash banks behind the flashstart and
  flashsize shown here
* :doc:`efi<efi>` for the tables and the memory map of the EFI firmware which
  started U-Boot, where the efi_table shown here comes from
* :doc:`sbi<riscv/sbi>` for the firmware which started U-Boot on RISC-V
* :doc:`reginfo<reginfo>` for the PowerPC registers which map the memory and
  the buses these addresses are in
* :doc:`clocks<clocks>` for the SoC's own report of the clock rates behind the
  frequencies shown here, and :doc:`clock<rockchip/clock>` for the same on an
  RK3288
* :doc:`pinmon<uniphier/pinmon>` for the boot mode pins of a UniPhier SoC,
  which say where the image U-Boot is running from came from
