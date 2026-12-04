.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: kaslrseed (command)

kaslrseed command
=================

Synopsis
--------

::

    kaslrseed

Description
-----------

The kaslrseed command takes eight bytes from the hardware random number
generator and writes them to the `kaslr-seed` property of the `/chosen` node
of the working device tree. Linux uses that seed to place its kernel image at
an address which cannot be predicted (KASLR), so a fresh one is needed on
every boot.

The working device tree is the one *fdt addr* has selected, so that command
comes first. The bytes come from the first device of the RNG uclass and any
seed already in the node is replaced.

The *booti*, *bootm* and *bootz* commands add a seed of their own to the
device tree they pass to the Operating System, leaving an existing one alone,
so this command is seldom needed. It says so each time it runs.

Example
-------

This copies sandbox's control device tree to free memory, leaving room for the
property to be added, and writes a seed into it. Running the command a second
time replaces the value, and the bytes differ on each run::

    => fdt move $fdtcontroladdr 10000 11000
    Working FDT set to 10000
    => kaslrseed
    Notice: a /chosen/kaslr-seed is automatically added to the device-tree when booted via booti/bootm/bootz therefore using this command is likely no longer needed
    => fdt print /chosen kaslr-seed
    kaslr-seed = <0x7daa07b0 0xf9334dec>
    => kaslrseed
    Notice: a /chosen/kaslr-seed is automatically added to the device-tree when booted via booti/bootm/bootz therefore using this command is likely no longer needed
    => fdt print /chosen kaslr-seed
    kaslr-seed = <0x88403300 0xb9e76c6c>

With no working device tree the command says which command to use instead::

    => kaslrseed
    Notice: a /chosen/kaslr-seed is automatically added to the device-tree when booted via booti/bootm/bootz therefore using this command is likely no longer needed
    No FDT memory address configured. Please configure
    the FDT address via "fdt addr <address>" command.
    Aborting!

Configuration
-------------

The command is only available if CONFIG_CMD_KASLRSEED=y, which needs
CONFIG_DM_RNG=y.

Return value
------------

The return value $? is 0 (true) if the seed is written, and 1 (false) if no
working device tree is set, if there is no RNG device or it cannot be read, or
if the device tree has no room for the property.

See also
--------

* :doc:`fdt<fdt>` for selecting the working device tree, and for *fdt chosen*,
  which adds the same seed along with the rest of the /chosen node
* :doc:`rng<rng>` for reading the random number generator directly
* :doc:`booti<booti>` and :doc:`bootm<bootm>` for booting an Operating System,
  which add a seed on the way
