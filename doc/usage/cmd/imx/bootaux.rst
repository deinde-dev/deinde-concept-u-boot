.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: bootaux (command)

bootaux command
===============

Synopsis
--------

::

    bootaux <address> [<core>]

Description
-----------

The bootaux command starts the auxiliary core of an i.MX part: the Cortex-M4,
M7 or M33 which sits beside the Cortex-A cores and runs its own firmware. The
command points that core at an image already in memory and releases it from
reset. U-Boot carries on afterwards; the auxiliary core runs alongside it and
is not stopped by anything U-Boot goes on to do.

address
    the address of the image, in hex, as seen by the core being started. For
    the Cortex-M that is its own view of memory, which is not the address the
    A core would use for the same bytes — see below.

core
    which auxiliary core to start, in decimal. The default is 0, which is the
    only core on most parts. i.MX8QM has two, and i.MX9 numbers them 0 for
    CM33, 1 for CM70, 7 for CM71 and 8 for CM33 in synchronous mode.

Three different implementations answer to this name, and they differ in more
than detail.

i.MX6SX, i.MX7D and i.MX8M
~~~~~~~~~~~~~~~~~~~~~~~~~~

Here U-Boot builds the core's reset vector itself. The Cortex-M expects the
initial stack pointer and program counter as the first two words of its TCM,
which the A core reaches at MCU_BOOTROM_BASE_ADDR, so the command works those
two values out and writes them there before releasing the core.

A raw binary is taken to begin with its vector table, so the first word is
the stack pointer and the second the program counter. The command works out
which it has been given by looking for an ELF header, and the check prints
``## No elf image at address ...`` when there is none, so a perfectly good raw
binary is announced with what reads as an error before it is started. An ELF
file is loaded by a small loader of its own: each PT_LOAD segment is copied to
the host address its physical address maps to, through the table the board
provides
with ``imx_bootaux_get_hostmap()``, and the entry point comes from the ELF
header. The stack is taken from the first non-empty segment on a 64-bit host
and left at zero on a 32-bit one, which is why an i.MX6SX or i.MX7D ELF image
has to carry a sane stack pointer in its own vector table.

The core is then released by clearing its reset bit in the SRC on i.MX6SX and
i.MX7D, or by an SMC call to the firmware below U-Boot on i.MX8M. Only ELF32
is understood; an ELF64 file is not rejected but is read as if it were ELF32.

A board with no host mapping table gets nothing loaded: every segment of an
ELF image is reported as an invalid auxiliary core address and the command
fails.

i.MX8
~~~~~

Here the system controller does the work. The command asks it to power the
core and its messaging unit on, copies the image into the core's own RAM, and
asks the controller to start the core there. The address given is therefore
the A core's view of a buffer in DRAM, and it must not already be in that RAM
— the command refuses an address inside that window rather than copying a
region onto itself.

How much is copied is fixed rather than taken from the image: 128KB for a
Cortex-M4. i.MX8QM has two M4s, numbered 0 and 1. On i.MX8QXP core 0 is the
M4 and core 1 is the HiFi DSP, whose RAM is 2KB, so the same command name
starts quite different hardware depending on the number given.

i.MX9
~~~~~

Here an SMC call to the firmware below U-Boot starts the core, and the
command checks the address first. It must lie in DRAM, in the TCM of the core
being started, or in FlexSPI, and it is interpreted as the M core sees it; an
address outside all three is refused. Where the part's system manager is
reached through SCMI, the core must also have been prepared beforehand with
:doc:`prepaux<prepaux>`, which powers it up, and the command says so rather
than starting a core which is not ready. On i.MX91 and i.MX93 there is nothing
to prepare, so that check always passes.

Where an i.MX9 part boots with AHAB, this command is replaced by
:doc:`bootaux_cntr<bootaux_cntr>`, which takes a signed container rather
than a bare image.

Example
-------

The output is derived from the code rather than captured. The lab does hold an
i.MX93 and a Colibri iMX8X, but a core this command has started keeps running
across a reset, so the tests which run there never ask for one.

This loads an M4 image from a FAT filesystem and starts the core, on an
i.MX7D. The addresses are the A core's for the load and the M core's for the
start, which is the part most often got wrong::

    => fatload mmc 0:1 0x80000000 hello_world.bin
    74312 bytes read in 12 ms (5.9 MiB/s)
    => bootaux 0x7f8000
    ## No elf image at address 0x007f8000
    ## Starting auxiliary core stack = 0x20000400, pc = 0x1FFF8299...

Starting a core which is already running does nothing and succeeds::

    => bootaux 0x7f8000
    ## Auxiliary core is already up

On an i.MX9 whose system manager is reached through SCMI, the core has to be
prepared first, and the command says so when it has not been::

    => bootaux 0x1ffe0000
    ## Not prepared, run 'prepaux [coreid]' first

An i.MX9 address in none of the three regions is refused, with a reminder of
which view of memory the command wants::

    => bootaux 1
    Error: Image's address 0x1 is invalid
         Address should be memory from M core view,
         For example: 0x1ffe0000 for TCML in secure

On i.MX8 the core number is checked instead, once when asking whether the core
is running and once when asking for it to be started, so a number the part
does not have is reported twice and nothing is powered on::

    => bootaux 1 5
    Not support this core, ID:5
    Not support this core boot up, ID:5

Configuration
-------------

Which of the three implementations is built follows the SoC:
arch/arm/mach-imx/imx_bootaux.c for i.MX6SX, i.MX7D and i.MX8M,
arch/arm/mach-imx/imx8/cpu.c for i.MX8QM and i.MX8QXP, and
arch/arm/mach-imx/imx9/imx_bootaux.c for i.MX9. The first two want
CONFIG_IMX_BOOTAUX=y; the i.MX9 one is built on every board of that SoC,
since arch/arm/mach-imx/imx9/Makefile adds it to U-Boot proper without a
CONFIG of its own. On i.MX9 with CONFIG_AHAB_BOOT=y the command is not
registered at all and :doc:`bootaux_cntr<bootaux_cntr>` takes its place.

Return value
------------

The return value $? is 0 (true) when the core has been started, and also when
it was already running, which the command reports and treats as success. It is
1 (false) when the address is zero, when the image cannot be loaded, when the
core is not prepared, when the address is outside the regions the part
allows, or when the firmware or system controller refuses the request.

Giving no address at all shows the usage message, which also gives 1.

See also
--------

* :doc:`prepaux<prepaux>` for powering an i.MX9 auxiliary core up, which
  this command needs before it will start one
* :doc:`stopaux<stopaux>` for stopping an i.MX9 auxiliary core again
* :doc:`bootaux_cntr<bootaux_cntr>` for the signed-container form this
  command gives way to on an i.MX9 board built for AHAB
* :doc:`bootelf<../bootelf>` for starting an ELF image on the main core, which
  uses U-Boot's own ELF loader rather than the cut-down one here
* :doc:`go<../go>` for jumping to a raw image on the main core
* :doc:`rproc<../rproc>` for the generic way of loading and starting a remote
  processor, which covers the same hardware through driver model
