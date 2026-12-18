.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hsdk_go (command)

hsdk_go command
===============

Synopsis
--------

::

    hsdk_go
    hsdk_go halt

Description
-----------

The hsdk_go command starts a stand-alone application on the ARC HS
Development Kit (HSDK) and the ARC HS4x/HS4xD Development Kit
(HSDK-4xD), the boards documented in board/synopsys/hsdk.

It is the counterpart of :doc:`hsdk_init<hsdk_init>`, which configures
the cluster and leaves the chosen CPUs halted at their reset vector. This
command gives each of them the address to start at, releases them all at
once by writing the SoC's CPU-start register, and then jumps to the
application on CPU 0 itself. U-Boot is gone from that moment: the command
does not return, and the board has to be reset to get the prompt back.

Unlike :doc:`go<../go>`, which starts one program at one address, this
command starts the same or a different program on each of the four CPUs,
which is why the entry addresses come from the environment rather than
from the command line.

With the *halt* parameter CPU 0 halts before releasing the other CPUs
rather than entering the application, so every CPU is left halted with
the application loaded and the hardware configured, for a debugger
attached over the board's built-in JTAG probe to take over.

The command does not load the application: use
:doc:`fatload<../fatload>`, :doc:`tftpboot<../tftpboot>` or another load
command first, and the :doc:`dcache<../dcache>` command to flush the data
cache if the application is written through it.

Environment
~~~~~~~~~~~

core_mask
    which of the four CPUs to start, one bit each, 0x1 to 0xf. It is read
    again here, so it must still say what it said when hsdk_init ran

core_entry_0 ... core_entry_3
    the address each CPU starts at. One is needed for each CPU named in
    *core_mask*, and the others are ignored

Example
-------

This loads an application from the first partition of the SD card, points
both CPUs of a two-core configuration at it and starts it::

    hsdk# run hsdk_hs38x2
    hsdk# hsdk_init
    CPU start mask is 0x3
    hsdk# fatload mmc 0:1 0x82000000 app.bin
    reading app.bin
    22056 bytes read in 5 ms (4.2 MiB/s)
    hsdk# dcache flush
    hsdk# setenv core_entry_0 0x82000000
    hsdk# setenv core_entry_1 0x82000000
    hsdk# hsdk_go
    CPU start mask is 0x3

With *halt*, the CPUs stop at the first instruction and wait for a
debugger::

    hsdk# hsdk_go halt
    CPU start mask is 0x3
    CPU will halt before application start, start application with debugger.

An entry address which is missing for a CPU that is to be started stops
the command::

    hsdk# setenv core_entry_1
    hsdk# hsdk_go
    CPU 1 is used, but 'core_entry_1' is not defined

So does any parameter other than *halt*::

    hsdk# hsdk_go run
    Unrecognised parameter: 'run'

The output above is derived from the code rather than captured, since no
HSDK board is available to run it on.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/synopsys/hsdk/hsdk.c, which is part of every build of
hsdk_defconfig and hsdk_4xd_defconfig, the only boards using it.

Return value
------------

The command does not return when it starts the application, so there is
no return value to see in that case. The return value $? is 1 (false)
when U-Boot is built for the other board type, when the parameter is
neither absent nor *halt*, when U-Boot is not running on CPU 0, or when
*core_mask* or one of the needed *core_entry_N* variables is missing or
out of range.

Booting an operating system with :doc:`bootm<../bootm>` releases the
CPUs in the same way, and reads *core_mask* to do it, so an application
which is a Linux image does not need this command.

See also
--------

* :doc:`hsdk_init<hsdk_init>` for configuring the cluster, which this
  command expects to have been done
* :doc:`hsdk_clock<hsdk_clock>` for the clock rates the application runs at
* :doc:`go<../go>` for starting an application on the CPU U-Boot runs on,
  which every board has
* :doc:`bootm<../bootm>` for booting an operating system, which starts the
  other CPUs itself
* :doc:`setenv<../setenv>` for setting the entry addresses
