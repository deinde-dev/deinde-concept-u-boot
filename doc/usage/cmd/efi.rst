.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2020, Heinrich Schuchardt <xypron.glpk@gmx.de>

.. index::
   single: efi (command)

efi command
===========

Synopsis
--------

::

    efi image
    efi mem
    efi memsync [-v]
    efi tables

Description
-----------

The *efi* command provides information about the EFI environment U-Boot is
running in, when it is started from EFI.

When running as an EFI app, this command queries EFI boot services for the
information. When running as an EFI payload, EFI boot services have been
stopped, so it uses the information collected by the boot stub before that
happened.

The command is available when CONFIG_EFI_CLIENT is enabled. Sandbox enables
it as well, in one of two emulated modes, so that the command can be tried
on a host machine:

CONFIG_EFI_CLIENT_SANDBOX
    An emulated payload, as plain sandbox builds. U-Boot builds the
    information table itself, with a system table and a memory map, and the
    two app-only sub-commands report an error, as they do on any payload.

CONFIG_EFI_CLIENT_SANDBOX_APP
    An emulated app, as the sandbox64 build uses. U-Boot provides a system
    table whose boot services report the same memory map, along with a
    loaded-image record, so every sub-command runs.

The addresses reported in either mode are made up. The memory map holds
pointers into sandbox's emulated RAM, so *efi memsync* shows host addresses
where a real machine shows the physical ones.

efi image
~~~~~~~~~

This shows the loaded image path information for the currently running EFI
application. The loaded image protocol provides access to the device path
from which the image was loaded.

The output shows the file path in EFI device path format, displayed as a
human-readable Unicode string.

This needs the boot services, so it works in the app only. On a payload it
reports that the sub-command is available in the app alone.

efi mem
~~~~~~~

This shows the EFI memory map in the same format as the *efidebug memmap*
command. One line is printed per memory region with the following fields:

Type
    Memory type, named as in the UEFI specification without the leading
    'Efi' and the trailing 'Type', e.g. ConventionalMemory for
    EfiConventionalMemory.

Start, End
    Physical start and end address of the region. The virtual addresses of
    the regions are not shown: the memory map is identity mapped when this
    command can be used, i.e. before SetVirtualAddressMap() is called, so
    the virtual address field of the memory map carries no information.

Attributes
    The attributes of the region as a '|'-separated list of mnemonics,
    e.g. UC for EFI_MEMORY_UC and RT for EFI_MEMORY_RUNTIME. When the
    region carries ISA-specific attributes (EFI_MEMORY_ISA_VALID is set),
    the ISA-specific field is shown as ISA=<value>. Attribute bits without
    a mnemonic are shown as a hexadecimal value.

efi memsync
~~~~~~~~~~~

This synchronizes EFI reserved memory regions with the device tree's
reserved-memory nodes. When running as an EFI application, U-Boot can access
the EFI memory map to identify regions that EFI considers reserved (such as
runtime services code/data, ACPI tables, etc.). This command compares these
EFI reserved regions with the device tree's /reserved-memory nodes and adds
any missing regions to prevent Linux from using memory that EFI has reserved.

Use the optional '-v' flag for verbose output showing the detailed memory
map analysis and the reserved-memory nodes which the devicetree ends up
with. Without this flag only the regions added, and any error, are shown.

A region is taken as covered where it overlaps a reserved-memory node, so
running the sub-command twice adds nothing the second time. The reg property
of each new node is written with the number of address and size cells which
the /reserved-memory node uses; where there is no such node one is created
with two of each.

This is useful for ensuring proper memory management when transitioning from
EFI boot services to the operating system, particularly in complex firmware
environments where EFI may have reserved memory regions not explicitly
documented in the device tree.

Like *efi image* this reads the live memory map through the boot services, so
it works in the app only. It is not available on x86 either.

efi tables
~~~~~~~~~~

This shows a list of the EFI tables provided in the system table. These use
GUIDs so it is not possible in general to show the name of a table. But some
effort is made to provide a useful table, where the GUID is known by U-Boot.


Example
-------

::

    => efi image
    Loaded-image path: u-boot-app.efi

    => efi mem
    EFI table at 0, memory map 000000001a977d90, size 1860, key 9e7, version 1, descr. size 0x30
    Type                    Start            End              Attributes
    ======================= ================ ================ ==========
    BootServicesCode        0000000000000000-0000000000001000 UC|WC|WT|WB
    ConventionalMemory      0000000000001000-00000000000a0000 UC|WC|WT|WB
    ConventionalMemory      0000000000100000-0000000000800000 UC|WC|WT|WB
    ACPIMemoryNVS           0000000000800000-0000000000808000 UC|WC|WT|WB
    ConventionalMemory      0000000000808000-000000000080b000 UC|WC|WT|WB
    ACPIMemoryNVS           000000000080b000-000000000080c000 UC|WC|WT|WB
    ConventionalMemory      000000000080c000-0000000000810000 UC|WC|WT|WB
    ACPIMemoryNVS           0000000000810000-0000000000900000 UC|WC|WT|WB
    BootServicesData        0000000000900000-0000000001780000 UC|WC|WT|WB
    ConventionalMemory      0000000001780000-000000000bb75000 UC|WC|WT|WB
    LoaderData              000000000bb75000-000000001bb75000 UC|WC|WT|WB
    BootServicesData        000000001bb75000-000000001bb95000 UC|WC|WT|WB
    ConventionalMemory      000000001bb95000-000000001dd24000 UC|WC|WT|WB
    LoaderCode              000000001dd24000-000000001ddfe000 UC|WC|WT|WB
    ConventionalMemory      000000001ddfe000-000000001de99000 UC|WC|WT|WB
    BootServicesData        000000001de99000-000000001dea9000 UC|WC|WT|WB
    LoaderData              000000001dea9000-000000001deac000 UC|WC|WT|WB
    BootServicesData        000000001deac000-000000001e58e000 UC|WC|WT|WB
    BootServicesCode        000000001e58e000-000000001e642000 UC|WC|WT|WB
    BootServicesData        000000001e642000-000000001e672000 UC|WC|WT|WB
    BootServicesCode        000000001e672000-000000001e753000 UC|WC|WT|WB
    BootServicesData        000000001e753000-000000001e7b8000 UC|WC|WT|WB
    BootServicesCode        000000001e7b8000-000000001e7c1000 UC|WC|WT|WB
    BootServicesData        000000001e7c1000-000000001e7c6000 UC|WC|WT|WB
    BootServicesCode        000000001e7c6000-000000001e7e6000 UC|WC|WT|WB
    BootServicesData        000000001e7e6000-000000001e7e8000 UC|WC|WT|WB
    BootServicesCode        000000001e7e8000-000000001e7f2000 UC|WC|WT|WB
    BootServicesData        000000001e7f2000-000000001e7f3000 UC|WC|WT|WB
    BootServicesCode        000000001e7f3000-000000001e7fb000 UC|WC|WT|WB
    BootServicesData        000000001e7fb000-000000001e7fc000 UC|WC|WT|WB
    BootServicesCode        000000001e7fc000-000000001e80c000 UC|WC|WT|WB
    BootServicesData        000000001e80c000-000000001e80f000 UC|WC|WT|WB
    BootServicesCode        000000001e80f000-000000001e812000 UC|WC|WT|WB
    BootServicesData        000000001e812000-000000001e819000 UC|WC|WT|WB
    BootServicesCode        000000001e819000-000000001e82b000 UC|WC|WT|WB
    BootServicesData        000000001e82b000-000000001e834000 UC|WC|WT|WB
    BootServicesCode        000000001e834000-000000001e842000 UC|WC|WT|WB
    BootServicesData        000000001e842000-000000001e851000 UC|WC|WT|WB
    BootServicesCode        000000001e851000-000000001e85c000 UC|WC|WT|WB
    BootServicesData        000000001e85c000-000000001e867000 UC|WC|WT|WB
    BootServicesCode        000000001e867000-000000001e87d000 UC|WC|WT|WB
    BootServicesData        000000001e87d000-000000001e886000 UC|WC|WT|WB
    BootServicesCode        000000001e886000-000000001e8aa000 UC|WC|WT|WB
    BootServicesData        000000001e8aa000-000000001e8ad000 UC|WC|WT|WB
    BootServicesCode        000000001e8ad000-000000001e8c1000 UC|WC|WT|WB
    BootServicesData        000000001e8c1000-000000001e8c8000 UC|WC|WT|WB
    BootServicesCode        000000001e8c8000-000000001e8e1000 UC|WC|WT|WB
    BootServicesData        000000001e8e1000-000000001e8e4000 UC|WC|WT|WB
    BootServicesCode        000000001e8e4000-000000001e8ea000 UC|WC|WT|WB
    BootServicesData        000000001e8ea000-000000001e8ec000 UC|WC|WT|WB
    BootServicesCode        000000001e8ec000-000000001e8ff000 UC|WC|WT|WB
    BootServicesData        000000001e8ff000-000000001e904000 UC|WC|WT|WB
    BootServicesCode        000000001e904000-000000001e91a000 UC|WC|WT|WB
    BootServicesData        000000001e91a000-000000001e91c000 UC|WC|WT|WB
    BootServicesCode        000000001e91c000-000000001e929000 UC|WC|WT|WB
    BootServicesData        000000001e929000-000000001e92c000 UC|WC|WT|WB
    BootServicesCode        000000001e92c000-000000001e932000 UC|WC|WT|WB
    BootServicesData        000000001e932000-000000001e934000 UC|WC|WT|WB
    BootServicesCode        000000001e934000-000000001e935000 UC|WC|WT|WB
    BootServicesData        000000001e935000-000000001e936000 UC|WC|WT|WB
    BootServicesCode        000000001e936000-000000001e93b000 UC|WC|WT|WB
    BootServicesData        000000001e93b000-000000001e940000 UC|WC|WT|WB
    BootServicesCode        000000001e940000-000000001e94c000 UC|WC|WT|WB
    BootServicesData        000000001e94c000-000000001e94e000 UC|WC|WT|WB
    BootServicesCode        000000001e94e000-000000001e96b000 UC|WC|WT|WB
    BootServicesData        000000001e96b000-000000001e96c000 UC|WC|WT|WB
    BootServicesCode        000000001e96c000-000000001e976000 UC|WC|WT|WB
    BootServicesData        000000001e976000-000000001e977000 UC|WC|WT|WB
    BootServicesCode        000000001e977000-000000001e978000 UC|WC|WT|WB
    BootServicesData        000000001e978000-000000001e97a000 UC|WC|WT|WB
    BootServicesCode        000000001e97a000-000000001e98f000 UC|WC|WT|WB
    BootServicesData        000000001e98f000-000000001e992000 UC|WC|WT|WB
    BootServicesCode        000000001e992000-000000001e994000 UC|WC|WT|WB
    BootServicesData        000000001e994000-000000001e996000 UC|WC|WT|WB
    BootServicesCode        000000001e996000-000000001e99d000 UC|WC|WT|WB
    BootServicesData        000000001e99d000-000000001e9a4000 UC|WC|WT|WB
    BootServicesCode        000000001e9a4000-000000001e9a8000 UC|WC|WT|WB
    BootServicesData        000000001e9a8000-000000001e9ae000 UC|WC|WT|WB
    BootServicesCode        000000001e9ae000-000000001e9b2000 UC|WC|WT|WB
    BootServicesData        000000001e9b2000-000000001e9b4000 UC|WC|WT|WB
    BootServicesCode        000000001e9b4000-000000001e9ef000 UC|WC|WT|WB
    BootServicesData        000000001e9ef000-000000001e9f1000 UC|WC|WT|WB
    BootServicesCode        000000001e9f1000-000000001e9f5000 UC|WC|WT|WB
    BootServicesData        000000001e9f5000-000000001e9fd000 UC|WC|WT|WB
    BootServicesCode        000000001e9fd000-000000001ea00000 UC|WC|WT|WB
    BootServicesData        000000001ea00000-000000001ec02000 UC|WC|WT|WB
    BootServicesCode        000000001ec02000-000000001ec0a000 UC|WC|WT|WB
    BootServicesData        000000001ec0a000-000000001ec0f000 UC|WC|WT|WB
    RuntimeServicesData     000000001ec0f000-000000001ecd0000 UC|WC|WT|WB|RT
    BootServicesCode        000000001ecd0000-000000001ece5000 UC|WC|WT|WB
    BootServicesData        000000001ece5000-000000001ece6000 UC|WC|WT|WB
    BootServicesCode        000000001ece6000-000000001ecea000 UC|WC|WT|WB
    BootServicesData        000000001ecea000-000000001eced000 UC|WC|WT|WB
    BootServicesCode        000000001eced000-000000001ecf6000 UC|WC|WT|WB
    BootServicesData        000000001ecf6000-000000001ecf7000 UC|WC|WT|WB
    BootServicesCode        000000001ecf7000-000000001ecf8000 UC|WC|WT|WB
    BootServicesData        000000001ecf8000-000000001ecfa000 UC|WC|WT|WB
    BootServicesCode        000000001ecfa000-000000001ecfd000 UC|WC|WT|WB
    BootServicesData        000000001ecfd000-000000001ecfe000 UC|WC|WT|WB
    BootServicesCode        000000001ecfe000-000000001ecff000 UC|WC|WT|WB
    BootServicesData        000000001ecff000-000000001ed00000 UC|WC|WT|WB
    BootServicesCode        000000001ed00000-000000001ed16000 UC|WC|WT|WB
    BootServicesData        000000001ed16000-000000001ed17000 UC|WC|WT|WB
    BootServicesCode        000000001ed17000-000000001ed19000 UC|WC|WT|WB
    BootServicesData        000000001ed19000-000000001ed2c000 UC|WC|WT|WB
    BootServicesCode        000000001ed2c000-000000001ed2e000 UC|WC|WT|WB
    BootServicesData        000000001ed2e000-000000001f12e000 UC|WC|WT|WB
    BootServicesCode        000000001f12e000-000000001f132000 UC|WC|WT|WB
    BootServicesData        000000001f132000-000000001f133000 UC|WC|WT|WB
    BootServicesCode        000000001f133000-000000001f137000 UC|WC|WT|WB
    BootServicesData        000000001f137000-000000001f13d000 UC|WC|WT|WB
    BootServicesCode        000000001f13d000-000000001f147000 UC|WC|WT|WB
    BootServicesData        000000001f147000-000000001f148000 UC|WC|WT|WB
    BootServicesCode        000000001f148000-000000001f14d000 UC|WC|WT|WB
    BootServicesData        000000001f14d000-000000001f4ed000 UC|WC|WT|WB
    RuntimeServicesData     000000001f4ed000-000000001f5ed000 UC|WC|WT|WB|RT
    RuntimeServicesCode     000000001f5ed000-000000001f6ed000 UC|WC|WT|WB|RT
    ReservedMemory          000000001f6ed000-000000001f76d000 UC|WC|WT|WB
    ACPIReclaimMemory       000000001f76d000-000000001f77f000 UC|WC|WT|WB
    ACPIMemoryNVS           000000001f77f000-000000001f7ff000 UC|WC|WT|WB
    BootServicesData        000000001f7ff000-000000001fe00000 UC|WC|WT|WB
    ConventionalMemory      000000001fe00000-000000001fe77000 UC|WC|WT|WB
    BootServicesData        000000001fe77000-000000001fe97000 UC|WC|WT|WB
    BootServicesCode        000000001fe97000-000000001feca000 UC|WC|WT|WB
    BootServicesData        000000001feca000-000000001fedb000 UC|WC|WT|WB
    BootServicesCode        000000001fedb000-000000001fef4000 UC|WC|WT|WB
    RuntimeServicesData     000000001fef4000-000000001ff78000 UC|WC|WT|WB|RT
    ACPIMemoryNVS           000000001ff78000-0000000020000000 UC|WC|WT|WB
    MemoryMappedIO          00000000ffc00000-0000000100000000 UC|RT
    ReservedMemory          000000fd00000000-0000010000000000

    => efi tables
    000000001f8edf98  ee4e5898-3914-4259-9d6e-dc7bd79403cf  EFI_LZMA_COMPRESSED
    000000001ff2ace0  05ad34ba-6f02-4214-952e-4da0398e2bb9  EFI_DXE_SERVICES
    000000001f8ea018  7739f24c-93d7-11d4-9a3a-0090273fc14d  EFI_HOB_LIST
    000000001ff2bac0  4c19049f-4137-4dd3-9c10-8b97a83ffdfa  EFI_MEMORY_TYPE
    000000001ff2cb10  49152e77-1ada-4764-b7a2-7afefed95e8b  (unknown)
    000000001f9ac018  060cc026-4c0d-4dda-8f41-595fef00a502  EFI_MEM_STATUS_CODE_REC
    000000001f9ab000  eb9d2d31-2d88-11d3-9a16-0090273fc14d  SMBIOS table
    000000001fb7e000  eb9d2d30-2d88-11d3-9a16-0090273fc14d  EFI_GUID_EFI_ACPI1
    000000001fb7e014  8868e871-e4f1-11d3-bc22-0080c73c8881  ACPI table
    000000001e654018  dcfa911d-26eb-469f-a220-38b7dc461220  (unknown)

This is from the sandbox64 build, which emulates an app. The addresses are
pointers into sandbox's emulated RAM::

    => efi image
    Loaded-image path: /sandbox-app.efi

    => fdt addr $fdtcontroladdr
    Working FDT set to 719cdd0

    => efi memsync
    added reserved-memory node: efi-acpi-reclaim@10901000 (0x10901000 - 0x10a00fff)
    added reserved-memory node: efi-acpi-nvs@10a01000 (0x10a01000 - 0x10b00fff)
    added reserved-memory node: efi-rt-code@10b01000 (0x10b01000 - 0x10c00fff)
    added reserved-memory node: efi-rt-data@10c01000 (0x10c01000 - 0x10d00fff)
    added reserved-memory node: efi-reserved@10d01000 (0x10d01000 - 0x10e00fff)

    => efi memsync -v
    Comparing EFI memory-map with reserved-memory
    EFI Memory Map Analysis:
    ID   Type               Start            End              In DT?
    ------------------------------------------------------------------------
    4    acpi_reclaim       10901000         10a00fff         yes
    5    acpi_nvs           10a01000         10b00fff         yes
    6    rt_code            10b01000         10c00fff         yes
    7    rt_data            10c01000         10d00fff         yes
    8    reserved           10d01000         10e00fff         yes
    Regions added: 0
    ID   Name                 Start            Size
    ----------------------------------------------------------------
    0    efi-reserved@10d01000 10d01000         100000
    1    efi-rt-data@10c01000 10c01000         100000
    2    efi-rt-code@10b01000 10b01000         100000
    3    efi-acpi-nvs@10a01000 10a01000         100000
    4    efi-acpi-reclaim@10901000 10901000         100000
    5    tcg_event_log        100000           2000

The second run finds every region already covered, since the first added
them all.

On a payload the two app-only sub-commands report that they cannot run. This
is from plain sandbox, where the emulated firmware provides the tables::

    => efi image
    This command is only available in the app
    Command 'image' failed: Error 1

    => efi tables
    000000000f010000  8868e871-e4f1-11d3-bc22-0080c73c8881  ACPI table
    000000000f020000  f2fd1544-9794-4a2c-992e-e5bbcf20e394  SMBIOS3 table
    000000000f030000  b1b621d5-f19c-41a5-830b-d9152c69aae0  device tree

Return value
------------

The return value $? is 0 (true) if the sub-command succeeded and 1 (false) if
it failed. A missing or unknown sub-command, or too many arguments for the
sub-command given, shows the usage message and returns 1 as well.

See also
--------

* :doc:`efidebug<efidebug>` for the memory map and the tables of the UEFI
  sub-system which U-Boot provides itself
* :doc:`bdinfo<bdinfo>` for the board information U-Boot collects at start-up,
  which on x86 includes the address of the EFI information table
* :doc:`smbios<smbios>` for decoding the SMBIOS tables which the system table
  points to
