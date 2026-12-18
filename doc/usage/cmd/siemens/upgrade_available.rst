.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: upgrade_available (command)

upgrade_available command
=========================

Synopsis
--------

::

    upgrade_available

Description
-----------

The upgrade_available command counts the attempts to boot newly upgraded
software on a Siemens AXM board and, after three of them, puts the board back
on the software it was running before. The board's boot scripts run it after
the kernel has been loaded and before it is started, so that an image which
hangs or panics is counted and eventually given up on.

The count only runs while the *upgrade_available* variable is not zero, which
is how the upgrade sets the board watching. The kernel clears it once it is
satisfied that it has booted, and the command then does nothing at all.

While it is set, each run increments the *boot_retries* variable and saves
the environment, so the count survives the reset or the power cut which
follows a failed boot. Once the count passes 2, the command swaps the board
over to the other set of software:

* *partitionset_active* changes from A to B or from B to A
* *rootfs* and *rootfs_fallback* change places, as do *kernel_size* and
  *kernel_size_fallback* and *kernel_Off* and *kernel_Off_fallback*
* *bootargs*, *upgrade_available* and *boot_retries* are deleted, so the
  board comes up unwatched on the software which worked before

The environment is saved again and the board is reset, so the command does
not return. Where there is no *partitionset_active* to swap, none of that is
done: the command says so and returns an error instead, leaving the board to
carry on booting the software it was given.

The command takes no argument.

Example
-------

Saving the environment prints its own lines, which are left out here. With
the variable set, a run counts one attempt::

    => setenv upgrade_available 1
    => upgrade_available
    => printenv boot_retries
    boot_retries=1

With it clear, nothing happens and nothing is written::

    => setenv upgrade_available 0
    => upgrade_available
    => printenv boot_retries
    boot_retries=1

The third attempt swaps the software over and resets the board, so the
command does not come back. Where the environment has no active partition
set, the swap is refused::

    => env delete partitionset_active
    => upgrade_available
    partitionset_active missing.

Configuration
-------------

The command is built on the AXM board, where CONFIG_BOARD_AXM=y selects it
from the taurus board code; axm_defconfig is its only defconfig. The taurus
board itself sets CONFIG_BOARD_TAURUS=y and does not have the command. There
is no CONFIG option of its own.

Return value
------------

The return value $? is 0 (true) when the count is not running, when an
attempt has been counted and when the limit has not yet been passed. Where
the limit is passed and the swap is made, the board resets and nothing reads
a return value.

Where the swap is refused, because the environment has no
*partitionset_active*, the command returns -1. That is not one of U-Boot's
CMD_RET_SUCCESS and CMD_RET_FAILURE values, so what the shell makes of it is
not well defined; the commands which follow in the same line may not be run.

See also
--------

* :doc:`bootcount<../bootcount>` for the generic boot counter, which the
  bootlimit variable uses to the same end
* :doc:`env<../env>` for reading and setting the variables the command uses
* :doc:`saveenv<../saveenv>` for the save which each counted attempt does
* :doc:`reset<../reset>` for the reset which follows the swap
