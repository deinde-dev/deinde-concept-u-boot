.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: sdsetn (command)

sdsetn command
==============

Synopsis
--------

::

    sdsetn

Description
-----------

The sdsetn command finds the first SD card U-Boot knows about and puts its
device number in the *sd_first_dev* environment variable. It takes no
arguments; the framework shows the usage message for any.

It is the SD half of the pair described under :doc:`mmcsetn<mmcsetn>`: the
two share one search, which walks the MMC devices from 0 upwards,
initialises each one and stops at the first whose type matches. sdsetn stops
at an SD card where mmcsetn stops at an eMMC device, and writes a variable of
its own, so a script which needs both numbers runs both commands.

Nothing in U-Boot itself reads *sd_first_dev*; it is there for boot scripts,
where mmcsetn's variable also chooses the device the environment is saved to.

The command is built for every UniPhier board with CONFIG_MMC.

Example
-------

This is on a UniPhier LD20 reference board with a card in the slot, where the
eMMC is device 0 and the SD slot is device 1::

    => sdsetn
    => printenv sd_first_dev
    sd_first_dev=1

With no card in the slot the device cannot be initialised, so the search
reaches the end of the device list and the command fails silently, leaving
the variable alone.

Return value
------------

The return value $? is 0 if an SD card is found and 1 if none is. The command
prints nothing when it finds none, and leaves *sd_first_dev* as it is, so a
script which cares must read the return value rather than the variable.

See also
--------

* :doc:`mmcsetn<mmcsetn>` for the same search over eMMC devices rather than
  SD cards
* :doc:`mmc<../mmc>` for working with the card once its number is known
* :doc:`env<../env>` for reading the variable the command sets
* :doc:`pinmon<pinmon>` for which device the board was strapped to boot from,
  which need not be the one this command finds
