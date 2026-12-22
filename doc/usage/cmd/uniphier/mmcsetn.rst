.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mmcsetn (command)

mmcsetn command
===============

Synopsis
--------

::

    mmcsetn

Description
-----------

The mmcsetn command finds the first eMMC device U-Boot knows about and puts
its device number in the *mmc_first_dev* environment variable. It takes no
arguments; the framework shows the usage message for any.

A UniPhier SoC reaches its eMMC and its SD slot through separate
controllers, so the number U-Boot gives each one depends on which of them the
devicetree describes and in what order they probe. A boot script which has to
name the eMMC cannot write a fixed number, so it runs mmcsetn first and uses
``${mmc_first_dev}`` instead.

The search walks the MMC devices from 0 upwards and stops at the first which
reports itself as MMC rather than SD. It initialises each device it looks at,
so a card which is present but unusable costs a failed initialisation before
the search moves on.

The same search chooses the device U-Boot saves its own environment to,
through mmc_get_env_dev(), so the number the variable receives is the device
``saveenv`` writes to.

The command is built for every UniPhier board with CONFIG_MMC.

Example
-------

This is on a UniPhier LD20 reference board, where the eMMC is device 0 and
the SD slot is device 1::

    => mmcsetn
    => printenv mmc_first_dev
    mmc_first_dev=0
    => mmc dev ${mmc_first_dev}
    switch to partitions #0, OK
    mmc0(part 0) is current device

Return value
------------

The return value $? is 0 if an eMMC device is found and 1 if none is. The
command prints nothing when it finds none, and leaves *mmc_first_dev* as it
is, so a script which cares must read the return value rather than the
variable.

See also
--------

* :doc:`sdsetn<sdsetn>` for the same search over SD cards rather than eMMC
  devices
* :doc:`mmc<../mmc>` for working with the device once its number is known
* :doc:`env<../env>` for reading and saving the variable the command sets
* :doc:`pinmon<pinmon>` for which device the board was strapped to boot from,
  which need not be the one this command finds
