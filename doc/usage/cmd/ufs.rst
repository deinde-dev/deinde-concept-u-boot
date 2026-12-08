.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: ufs (command)

ufs command
===========

Synopsis
--------

::

    ufs init [<dev>]

Description
-----------

The ufs command starts the Universal Flash Storage controllers which U-Boot
knows about, so that the logical units of the attached device can be used.

A UFS device is reached through SCSI, so each logical unit it reports becomes a
SCSI device once the controller has started. The scsi command is therefore the
one which lists the units, selects the current one and reads and writes blocks;
ufs only starts the controller they sit behind.

dev
    controller number, counted from 0 in the order the controllers are bound

ufs init
~~~~~~~~

With a controller number this starts that controller alone, failing if there is
no such controller. With no number it starts every controller it can find,
which succeeds even when there is none.

Starting a controller brings up the link to the device, reads its descriptors,
sets the fastest power mode both ends support and binds a SCSI device for it.
The driver reports the power mode it has set, giving the gear, the number of
lanes and the mode for each direction. The scsi command's scan sub-command then
finds the logical units behind it.

A controller which has started already is left as it is, so asking for it
again does nothing and succeeds.

Example
-------

These are from sandbox, run with the test devicetree (``./u-boot -T``). That
has an emulated UFS controller, but it is disabled so that it does not appear
in every SCSI scan, so to begin with there is nothing for the command to find.
Starting every controller then says nothing and succeeds, there being none::

    => ufs init
    => echo $?
    0

Asking for a particular controller which is not there says so::

    => ufs init 3
    Cannot initialise UFS device 3 (err=-19: No such device)
    => echo $?
    1

Once the emulated controller is bound it can be started. The driver reports the
power mode it has set, here high-speed gear 3 on two lanes in each direction,
and 'scsi scan' then finds the device's one logical unit after the sandbox SCSI
drive::

    => bind /ufs-test sandbox_ufs
    => ufs init 0
    ufshcd_print_pwr_info() sandbox_ufs ufs-test: [RX, TX]: gear=[3, 3], lane[2, 2], pwr[FAST MODE, FAST MODE], rate = 2
    => scsi scan
    scanning bus for devices...
      Device 0: (0:0) Vendor: SANDBOX Prod.: FAKE DISK Rev: 1.0
                Type: Hard Disk
                Capacity: 2.0 MB = 0.0 GB (4096 x 512)
      Device 1: (0:0) Vendor: SANDBOX Prod.: UFS DISK Rev: 1.0
                Type: Hard Disk
                Capacity: 1.0 MB = 0.0 GB (2048 x 512)

The function name at the start of the power-mode line appears only where
CONFIG_LOGF_FUNC is enabled. See :doc:`scsi<scsi>` for reading and writing the
unit's blocks.

Return value
------------

The return value $? is 0 (true) if the controllers asked for have started and
1 (false) if one of them has not, or if the sub-command is not recognised or
its arguments are wrong.

Note that 'ufs init' with no controller number returns 0 even where the board
has no UFS controller at all, since it starts whatever it finds and there is
nothing to fail.

Configuration
-------------

The command is only available if CONFIG_CMD_UFS=y, which needs CONFIG_UFS=y
for the uclass itself, and that in turn needs CONFIG_SCSI=y. A driver for the
controller is needed as well, such as CONFIG_UFS_CADENCE, CONFIG_UFS_QCOM or
CONFIG_UFS_PCI, or CONFIG_UFS_SANDBOX for the emulated one on sandbox.

See also
--------

* :doc:`scsi<scsi>` for listing the logical units a started controller
  provides, and for reading and writing their blocks
* :doc:`lsblk<lsblk>` for listing every block device the board has, the UFS
  units among them
