.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2024 Google LLC
.. Written by Simon Glass <sjg@chromium.org>

.. index::
   single: efidebug (command)

efidebug command
================

Synopsis
--------

::

    efidebug boot add -b|-B <bootid> <label> <interface> <devnum>[:<part>] <file>
                      [-i|-I <interface> <devnum>[:<part>] <initrd>]
                      [-d|-D <interface> <devnum>[:<part>] <dtb>]
                      [-s '<options>']
    efidebug boot add -u <bootid> <label> <uri>
    efidebug boot rm <bootid> [<bootid> ...]
    efidebug boot dump
    efidebug boot next <bootid>
    efidebug boot order [<bootid> ...]
    efidebug capsule update [-v] <addr>
    efidebug capsule show <addr>
    efidebug capsule esrt
    efidebug capsule disk-update
    efidebug capsule result [<number>]
    efidebug defaults
    efidebug dh
    efidebug drivers
    efidebug ecpt
    efidebug images
    efidebug log
    efidebug media
    efidebug memmap [-s]
    efidebug query [-nv][-bs][-rt][-at]
    efidebug tables
    efidebug test bootmgr

Description
-----------

The *efidebug* command provides access to some EFI features, including boot
management, memory mapping, and system information.

The sub-command may be abbreviated, so long as the abbreviation is unique:
*efidebug mem* is *efidebug memmap*.

efidebug boot
~~~~~~~~~~~~~

The boot subcommands manage UEFI load options, which are held in the BootXXXX
variables, and the order in which the boot manager tries them, which is held in
BootOrder.

**efidebug boot add**
    Create or change a UEFI load option. ``<bootid>`` is a hexadecimal number
    of up to four digits naming the variable, so 1 gives Boot0001;
    ``<label>`` is the name shown for the option; and ``<interface>``,
    ``<devnum>[:<part>]`` and ``<file>`` name the device, partition and path
    the binary is loaded from.

    These options may follow, each at most once:

    ``-i <interface> <devnum>[:<part>] <initrd>``
        add an initial ramdisk, which the binary finds through the Linux
        initrd media GUID

    ``-d <interface> <devnum>[:<part>] <dtb>``
        add a device tree, which the binary finds through the EFI FDT GUID

    ``-s '<options>'``
        set the optional data, which the binary receives as its load options.
        It is stored as UTF-16, so the dump shows two bytes for each character

    ``-u <bootid> <label> <uri>``
        take the binary from a URI rather than a device, in place of the ``-b``
        option. This needs CONFIG_EFI_HTTP_BOOT

    The upper-case form of a device option (``-B``, ``-I``, ``-D``) records the
    whole device path, from the root of the system to the file. The lower-case
    form shortens it to the partition holding the file, so that the option
    still works when the device is attached elsewhere.

**efidebug boot rm**
    Delete the load option named by each ID given.

**efidebug boot dump**
    Show every load option which is defined: its attributes, its label, the
    device path of the binary and of the initrd and device tree where it has
    them, then a hex dump of its optional data.

**efidebug boot next**
    Set the BootNext variable, which names the load option to use for the next
    boot alone. No sub-command shows it.

**efidebug boot order**
    Show the boot order, as a numbered list of the load options in BootOrder
    with the label of each. An ID in the order with no option defined is shown
    as '(not defined)'. Given a list of IDs the command sets the order to that
    list instead, refusing the lot if any of the options is undefined.

efidebug capsule
~~~~~~~~~~~~~~~~

The capsule subcommands handle UEFI capsules, which carry a firmware update.
They are available only with CONFIG_EFI_HAVE_CAPSULE_SUPPORT. Each address is
hexadecimal, as elsewhere in U-Boot.

**efidebug capsule update**
    Process the capsule at the given address. With ``-v`` the capsule's GUID,
    flags and sizes are shown first. The update fails where no
    firmware-management driver claims the capsule's type.

**efidebug capsule show**
    Show the GUID, the flags and the sizes of the capsule at the given
    address, without processing it.

**efidebug capsule esrt**
    Show the EFI System Resource Table, which lists the firmware resources
    which a capsule may update. This needs CONFIG_EFI_ESRT.

**efidebug capsule disk-update**
    Process the capsules which are waiting in the EFI system partition. This
    needs CONFIG_EFI_CAPSULE_ON_DISK.

**efidebug capsule result**
    Show the result of a capsule update, taken from the CapsuleXXXX variable
    of the given number, which is a 16-bit value. Without a number the
    variable named by CapsuleLast is shown.

efidebug defaults
~~~~~~~~~~~~~~~~~

This shows the default filename which the boot manager looks for on a
removable device, and the PXE architecture number which the network boot
methods send. Both depend on the architecture U-Boot is built for.

efidebug dh
~~~~~~~~~~~

This shows every UEFI handle, with the U-Boot device it belongs to where there
is one, its device path and the GUID of each protocol installed on it other
than the device path itself.

efidebug drivers
~~~~~~~~~~~~~~~~

This shows the UEFI drivers, as a table of the handle, the driver name and the
image path. All drivers are built into U-Boot, so the image path is shown as
'<built-in>'.

efidebug ecpt
~~~~~~~~~~~~~

This shows the UEFI conformance profiles which U-Boot claims, from the EFI
Conformance Profiles Table, each as its GUID and its name. It needs
CONFIG_EFI_ECPT.

efidebug images
~~~~~~~~~~~~~~~

This shows the UEFI images which have been loaded, each as the range of
memory it occupies and the path it was loaded from. Nothing is shown where no
image has been loaded.

efidebug log
~~~~~~~~~~~~

This shows a log of EFI boot-services calls which have been handled since U-Boot
started. This can be useful to see what the app is doing, or even what U-Boot
itself has called.

Unlike the other sub-commands this one does not bring the EFI subsystem up
first, since doing so would add records of its own to the log.

efidebug media
~~~~~~~~~~~~~~

This shows a list of all EFI media devices, their likely U-Boot uclass, and
their corresponding device paths. Each EFI media device represents a block
device that was discovered through EFI boot services, such as hard drives, USB
storage, or other bootable media. The Media type column shows which U-Boot
driver subsystem would likely handle the device (e.g., "ahci" for SATA drives,
"usb" for USB storage). The device path shows the EFI device path for each
device, which can be useful for debugging boot issues or understanding the
system topology.

efidebug memmap
~~~~~~~~~~~~~~~

This shows the UEFI memory map, which displays all memory regions and their
types as known to the EFI loader subsystem. This includes information about
memory allocation, reserved regions, and available memory.

The entries come out in the order the firmware holds them, which need not be
the order of their addresses. The '-s' option sorts them by address, making
it easier to see the memory layout.

efidebug query
~~~~~~~~~~~~~~

This shows how much room the UEFI variable store has, for variables with the
given attributes: ``-nv`` for non-volatile, ``-bs`` for boot-service access,
``-rt`` for runtime access and ``-at`` for time-based authenticated write
access. At least one attribute is needed, since no variable can be stored
without one.

efidebug tables
~~~~~~~~~~~~~~~

This shows the UEFI configuration tables, each as its address, its GUID and
its name. Which tables are present depends on the board and on the options
U-Boot is built with.

efidebug test bootmgr
~~~~~~~~~~~~~~~~~~~~~

This runs the UEFI boot manager and starts the image it selects, reporting
what each step returned rather than leaving U-Boot. It is intended for
testing and needs CONFIG_EFI_BOOTMGR.

Example
-------

This shows managing UEFI load options on sandbox, which creates one for each
of its MMC devices as it starts::

    => efidebug boot add -b 3 Ubuntu mmc 1 /EFI/ubuntu/grubx64.efi -s 'root=/dev/sda2'
    => efidebug boot dump
    Boot0000:
    attributes: A-- (0x00000001)
      label: mmc 1
      file_path: /VenHw(e61d73b9-a384-4acc-aeab-82e828f3628b,0000000000000000)/SD(1)/SD(1)
      data:
        00000000: 4e ac 08 81 11 9f 59 4d 85 0e e2 1a 52 2c 59 b2  N.....YM....R,Y.
    ...
    Boot0003:
    attributes: A-- (0x00000001)
      label: Ubuntu
      file_path: /HD(1,MBR,0x2560cb8a,0x800,0x9000)/\EFI\ubuntu\grubx64.efi
      data:
        00000000: 72 00 6f 00 6f 00 74 00 3d 00 2f 00 64 00 65 00  r.o.o.t.=./.d.e.
        00000010: 76 00 2f 00 73 00 64 00 61 00 32 00 00 00        v./.s.d.a.2...
    => efidebug boot order 3 0
    => efidebug boot order
     1: Boot0003: Ubuntu
     2: Boot0000: mmc 1
    => efidebug boot next 3
    => efidebug boot rm 3
    => efidebug boot order
     1: Boot0003: (not defined)
     2: Boot0000: mmc 1

The same option with ``-B`` records the device path in full, rather than
shortening it to the partition::

    => efidebug boot add -B 3 Ubuntu mmc 1 /EFI/ubuntu/grubx64.efi
    => efidebug boot dump
    ...
    Boot0003:
    attributes: A-- (0x00000001)
      label: Ubuntu
      file_path: /VenHw(e61d73b9-a384-4acc-aeab-82e828f3628b,0000000000000000)/SD(1)/SD(1)/HD(1,MBR,0x2560cb8a,0x800,0x9000)/\EFI\ubuntu\grubx64.efi
      data:

This shows the firmware which a capsule may update, taken from the EFI System
Resource Table, then asks for the result of the last capsule to run. Sandbox
offers two raw firmware images and has run no capsule::

    => efidebug capsule esrt
    ========================================
    ESRT: fw_resource_count=2
    ESRT: fw_resource_count_max=2
    ESRT: fw_resource_version=1
    [entry 0]==============================
    ESRT: fw_class=985F2937-7C2E-5E9A-8A5E-8E063312964B
    ESRT: fw_type=system FW
    ESRT: fw_version=0
    ESRT: lowest_supported_fw_version=0
    ESRT: capsule_flags=0
    ESRT: last_attempt_version=0
    ESRT: last_attempt_status=success
    [entry 1]==============================
    ESRT: fw_class=9E339473-C2EB-530A-A69B-0CD6BBBED40E
    ESRT: fw_type=system FW
    ESRT: fw_version=0
    ESRT: lowest_supported_fw_version=0
    ESRT: capsule_flags=0
    ESRT: last_attempt_version=0
    ESRT: last_attempt_status=success
    ========================================
    => efidebug capsule result
    CapsuleLast doesn't exist

This shows the defaults, the conformance profiles and the room left in the
variable store::

    => efidebug defaults
    Default boot path: EFI\BOOT\BOOTSBOX.EFI
    PXE arch: 0xffffffea
    => efidebug ecpt
    cce33c35-74ac-4087-bce7-8b29b02eeb27  EFI EBBR 2.1 Conformance Profile
    => efidebug query -bs
    Max storage size 131048
    Remaining storage size 129856
    Max variable size 131016

This shows checking the EFI media devices::

    => efidebug media
    Device               Media type       Device Path
    -------------------  ---------------  -----------
    efi_media_1          ahci             PciRoot(0x0)/Pci(0x3,0x0)/
                                          Sata(0x0,0xFFFF,0x0)
    efi_media_2          pci              PciRoot(0x0)/Pci(0x5,0x0)

This shows the start of the UEFI memory map::

    => efidebug memmap
    Type                    Start            End              Attributes
    ======================= ================ ================ ==========
    ConventionalMemory      0000000000000000-0000000000100000 WB
    BootServicesData        0000000000100000-0000000000102000 WB
    ...

This shows checking the log, then using 'efidebug tables' to fully set up the
EFI-loader subsystem, then checking the log again::

    => efidebug log
    EFI log (size 158)
    0   alloc_pool bt-data size 33/51 buf 7fffd8448ad0 *buf 7c20010 ret OK
    1  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a80 *mem 7c20000 ret OK
    2   alloc_pool bt-data size 60/96 buf 7fffd8448ac0 *buf 7c1f010 ret OK
    3  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a60 *mem 7c1f000 ret OK
    4   alloc_pool bt-data size 60/96 buf 7fffd8448ac0 *buf 7c1e010 ret OK
    5  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a60 *mem 7c1e000 ret OK
    6 records
    => efidebug tables
    efi_var_to_file() Cannot persist EFI variables without system partition
    0000000017bfc010  36122546-f7ef-4c8f-bd9b-eb8525b50c0b  EFI Conformance Profiles Table
    0000000017bd4010  b122a263-3661-4f68-9929-78f8b0d62180  EFI System Resource Table
    0000000017bd8010  1e2ed096-30e2-4254-bd89-863bbef82325  TCG2 Final Events Table
    0000000017bd6010  eb66918a-7eef-402a-842e-931d21c38ae9  Runtime properties
    0000000008c49000  8868e871-e4f1-11d3-bc22-0080c73c8881  ACPI table
    0000000018c5b000  f2fd1544-9794-4a2c-992e-e5bbcf20e394  SMBIOS3 table
    => efidebug log
    EFI log (size a20)
    0   alloc_pool bt-data size 33/51 buf 7fffd8448ad0 *buf 7c20010 ret OK
    1  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a80 *mem 7c20000 ret OK
    2   alloc_pool bt-data size 60/96 buf 7fffd8448ac0 *buf 7c1f010 ret OK
    3  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a60 *mem 7c1f000 ret OK
    4   alloc_pool bt-data size 60/96 buf 7fffd8448ac0 *buf 7c1e010 ret OK
    5  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448a60 *mem 7c1e000 ret OK
    6  alloc_pages any-pages rt-data pgs 20/32 mem 7fffd8448838 *mem 7bfe000 ret OK
    7   alloc_pool rt-data size 60/96 buf 7fffd84487e0 *buf 7bfd010 ret OK
    8  alloc_pages any-pages rt-data pgs 1 mem 7fffd8448780 *mem 7bfd000 ret OK
    9   alloc_pool rt-data size 180/384 buf 56f190ffd890 *buf 7bfc010 ret OK
    10  alloc_pages any-pages rt-data pgs 1 mem 7fffd8448800 *mem 7bfc000 ret OK
    11   alloc_pool bt-data size 4 buf 7fffd8448840 *buf 7bfb010 ret OK
    12  alloc_pages any-pages bt-data pgs 1 mem 7fffd84487f0 *mem 7bfb000 ret OK
    13   alloc_pool bt-data size 10/16 buf 7fffd8448728 *buf 7bfa010 ret OK
    14  alloc_pages any-pages bt-data pgs 1 mem 7fffd84486d0 *mem 7bfa000 ret OK
    15   alloc_pool bt-data size 60/96 buf 7fffd84487e0 *buf 7bf9010 ret OK
    16  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448780 *mem 7bf9000 ret OK
    17   alloc_pool bt-data size 10000/65536 buf 56f19100fae0 *buf 7be8010 ret OK
    18  alloc_pages any-pages bt-data pgs 11/17 mem 7fffd84487d0 *mem 7be8000 ret OK
    19   alloc_pool acpi-nvs size 10000/65536 buf 56f19100fae8 *buf 7bd7010 ret OK
    20  alloc_pages any-pages acpi-nvs pgs 11/17 mem 7fffd84487d0 *mem 7bd7000 ret OK
    21   alloc_pool bt-data size 60/96 buf 7fffd84487d0 *buf 7bd6010 ret OK
    22  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448770 *mem 7bd6000 ret OK
    23   alloc_pool rt-data size 8 buf 7fffd8448818 *buf 7bd5010 ret OK
    24  alloc_pages any-pages rt-data pgs 1 mem 7fffd84487c0 *mem 7bd5000 ret OK
    25   alloc_pool bt-data size 8 buf 7fffd8448360 *buf 7bd4010 ret OK
    26  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448160 *mem 7bd4000 ret OK
    27   alloc_pool bt-data size f0/240 buf 7fffd8448378 *buf 7bd3010 ret OK
    28  alloc_pages any-pages bt-data pgs 1 mem 7fffd84482d0 *mem 7bd3000 ret OK
    29    free_pool buf 7bd3010 ret OK
    30   free_pages mem 7bd3000 pag 1 ret OK
    31   alloc_pool bt-data size 60/96 buf 7fffd84482d8 *buf 7bd3010 ret OK
    32  alloc_pages any-pages bt-data pgs 1 mem 7fffd8448280 *mem 7bd3000 ret OK
    33    free_pool buf 7bfa010 ret OK
    34   free_pages mem 7bfa000 pag 1 ret OK
    35   alloc_pool bt-data size f0/240 buf 7fffd8448380 *buf 7bfa010 ret OK
    36  alloc_pages any-pages bt-data pgs 1 mem 7fffd84482d0 *mem 7bfa000 ret OK
    37    free_pool buf 7bfa010 ret OK
    38   free_pages mem 7bfa000 pag 1 ret OK
    39    free_pool buf 7bd4010 ret OK
    40   free_pages mem 7bd4000 pag 1 ret OK
    41   alloc_pool bt-data size 61/97 buf 7fffd8448810 *buf 7bfa010 ret OK
    42  alloc_pages any-pages bt-data pgs 1 mem 7fffd84487c0 *mem 7bfa000 ret OK
    43   alloc_pool bt-data size 60/96 buf 7fffd8448800 *buf 7bd4010 ret OK
    44  alloc_pages any-pages bt-data pgs 1 mem 7fffd84487a0 *mem 7bd4000 ret OK
    45   alloc_pool bt-data size 60/96 buf 7fffd8448800 *buf 7bd2010 ret OK
    46  alloc_pages any-pages bt-data pgs 1 mem 7fffd84487a0 *mem 7bd2000 ret OK
    47   alloc_pool bt-data size 60/96 buf 7fffd8448810 *buf 7bd1010 ret OK
    48  alloc_pages any-pages bt-data pgs 1 mem 7fffd84487b0 *mem 7bd1000 ret OK
    49 records
    =>

Return value
------------

The return value $? is 0 (true) if the sub-command succeeded and 1 (false) if
it failed or if the sub-command is missing or unknown, in which case the usage
message is shown as well.

See also
--------

* :doc:`bootefi<bootefi>` for starting a UEFI binary, using the boot options
  which this command sets up
* :doc:`eficonfig<eficonfig>` for managing the same boot options through a
  menu
* :doc:`efi<efi>` for the EFI information available when U-Boot itself is
  started by EFI
* :doc:`fwu_mdata_read<fwu_mdata>` for the FWU metadata which records the
  bank a capsule update writes to
* :doc:`efigetenv<efigetenv>` for reading a single UEFI variable into the
  environment
* :doc:`guid<guid>` for generating an identifier in the order UEFI stores it
  in
