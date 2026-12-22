.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2020, Heinrich Schuchardt <xypron.glpk@gmx.de>

.. index::
   single: bootefi (command)

bootefi command
===============

Synopsis
--------

::

    bootefi <image_addr>[:<image_size>] [<initrd_addr>:<initrd_size>] [<fdt_address>]
    bootefi bootmgr [<fdt_addr>]
    bootefi hello [<fdt_addr>]
    bootefi selftest [<fdt_addr>]

Description
-----------

The *bootefi* command is used to launch a UEFI binary which can be any of

* UEFI application
* UEFI boot services driver
* UEFI run-time services driver

An operating system requires a hardware description which can either be
presented as ACPI table (CONFIG_GENERATE_ACPI_TABLE=y) or as device-tree.
The load address of the device-tree may be provided as parameter *fdt_addr*.
When launching a binary directly without this address, the bootefi command
will try to fall back in sequence to:

* the device-tree specified by environment variable *fdt_addr*
* the device-tree specified by environment variable *fdtcontroladdr*

The load address of the binary is specified by parameter *image_address*. A
command sequence to run a UEFI application might look like

::

    load mmc 0:2 $fdt_addr_r dtb
    load mmc 0:1 $kernel_addr_r /EFI/grub/grubaa64.efi
    bootefi $kernel_addr_r $fdt_addr_r

or

::

    env set bootargs root=/dev/vda1
    load mmc 0:1 $fdt_addr_r dtb
    load mmc 0:1 $kernel_addr_r vmlinux
    load mmc 0:1 $initrd_addr_r intird
    bootefi $kernel_addr_r $initrd_addr_r:$filesize $fdt_addr_r

The last UEFI binary loaded defines the image file path in the loaded image
protocol.

The value of the environment variable *bootargs* is converted from UTF-8 to
UTF-16 and passed as load options in the loaded image protocol to the UEFI
binary.

.. note::

    The bootefi command accepts one to three arguments.
    If the second argument contains a colon ':', it is assumed to specify the
    initial RAM disk.

image_addr
    Address of the UEFI binary.

image_size
    Size of the UEFI binary file. This argument is only needed if *image_addr*
    does not match the address of the last loaded UEFI binary. In this case
    a memory device path will be used as image file path in the loaded image
    protocol.

initrd_addr
    Address of the Linux initial RAM disk. If no address is specified, no RAM
    disk is used when booting. The argument is recognised by the colon which
    separates it from *initrd_size*, so both must be given: a '-' in its place
    is read as *fdt_addr* instead and a device-tree address after it is then
    one argument too many, which shows the usage message.

initrd_size
    Size of the Linux initial RAM disk.

fdt_addr
    Address of the device-tree or '-'. For direct invocation without an
    address, the environment variable $fdt_addr is used as first fallback,
    the address of U-Boot's internal device-tree $fdtcontroladdr as second
    fallback. The boot manager's selection order is described below.
    When using ACPI no device-tree shall be specified.

Note
    UEFI binaries that are contained in FIT images are launched via the
    *bootm* command.

UEFI boot manager
'''''''''''''''''

The UEFI boot manager is invoked by the *bootefi bootmgr* sub-command.
Here boot options are defined by UEFI variables with a name consisting of the
letters *Boot* followed by a four digit hexadecimal number, e.g. *Boot0001* or
*BootA03E*. The boot variable defines a label, the device path of the binary to
execute as well as the load options passed in the loaded image protocol.

If the UEFI variable *BootNext* is defined, it specifies the number of the boot
option to execute next. If no binary can be loaded via *BootNext* the variable
*BootOrder* specifies in which sequence boot options shall be tried.

The values of these variables can be managed using the U-Boot command
:doc:`efidebug<efidebug>`.

When using a device-tree rather than ACPI, the boot manager selects it in
the following order, from highest to lowest priority:

1. The address explicitly passed to ``bootefi bootmgr <fdt_addr>``.
2. The device-tree referenced by the selected *Boot####* load option.
3. The distro device-tree loaded from the filesystem containing the EFI binary.
4. The address in the environment variable *fdt_addr*.
5. The address of U-Boot's internal device-tree in *fdtcontroladdr*.

An explicit address overrides the stored device-tree choice for this
invocation only. This allows trying an alternative device-tree, for example
while debugging, without modifying the boot option. *Boot####* still selects
the EFI binary to execute. If a load-option device-tree is selected but cannot
be loaded, the boot manager returns an error instead of trying a lower-priority
source.

UEFI hello world application
''''''''''''''''''''''''''''

U-Boot can be compiled with a hello world application that can be launched using
the *bootefi hello* sub-command. A session might look like

::

    => env set bootargs 'Greetings to the world'
    => bootefi hello
    Booting <NULL>
    Hello, world!
    Running on UEFI 2.11
    Firmware vendor: Deinde Concept U-Boot
    Firmware revision: 20261200
    Have ACPI 2.0 table
    Load options: Greetings to the world
    File path: <none>
    Boot device: /MemoryMapped(0x0,0x611c2df98bc0,0x611c2df9a3c0)

The application is built into U-Boot rather than loaded from a file, so it
has no image file path and the device path it is booted from describes the
memory holding it. Which configuration tables it finds depends on the board;
this example is from sandbox, which provides ACPI tables.

UEFI selftest
'''''''''''''

U-Boot can be compiled with UEFI unit tests. These unit tests are invoked using
the *bootefi selftest* sub-command.

Which unit test is executed is controlled by the environment variable
*efi_selftest*. If this variable is not set, all unit tests that are not marked
as 'on request' are executed.

To show a list of the available unit tests the value *list* can be used

::

    => env set efi_selftest list
    => bootefi selftest

    Available tests:
    'block image transfer' - on request
    'block device'
    'configuration tables'
    ...

A single test is selected for execution by setting the *efi_selftest*
environment variable to match one of the listed identifiers

::

    => env set efi_selftest 'block image transfer'
    => bootefi selftest

Some of the tests execute the ExitBootServices() UEFI boot service and will not
return to the command line but require a board reset.

Configuration
-------------

To use the *bootefi* command you must specify CONFIG_CMD_BOOTEFI=y.
Booting a binary from memory requires CMD_BOOTEFI_BINARY=y.
The *bootefi bootmgr* sub-command requires CMD_BOOTEFI_BOOTMGR=y.
The *bootefi hello* sub-command requires CMD_BOOTEFI_HELLO=y.
The *bootefi selftest* sub-command depends on CMD_BOOTEFI_SELFTEST=y.

Return value
------------

The return value $? is 0 (true) if the payload runs and returns successfully
and 1 (false) if it cannot be run. An image address which is not a hexadecimal
number, a size or an initial RAM disk address of zero, or more arguments than
the command accepts show the usage message. Where the address holds no binary
which U-Boot has loaded, the command reports that no UEFI binary is known at
it.

See also
--------

* :doc:`bootm<bootm>` for launching UEFI binaries packed in FIT images
* :doc:`booti<booti>`, :doc:`bootm<bootm>`, :doc:`bootz<bootz>`,
  :doc:`zboot<x86/zboot>` for launching a Linux kernel without using the UEFI
  sub-system
* :doc:`efidebug<efidebug>` for setting UEFI boot variables and boot options
* :doc:`shim<shim>` for the settings which Shim reads when it starts
