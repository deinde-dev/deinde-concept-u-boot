.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mvebu_comphy_rx_training (command)

mvebu_comphy_rx_training command
================================

Synopsis
--------

::

    mvebu_comphy_rx_training <cp id> <comphy id>

Description
-----------

The mvebu_comphy_rx_training command runs the receiver training sequence for
one COMPHY lane of a Marvell Armada 7K or 8K board.

COMPHY is the block of SerDes lanes each CP110 carries, every lane of which
can be configured as PCIe, SATA, USB 3.0, SGMII, RXAUI or SFI. A lane
carrying SFI, which is 10 Gigabit Ethernet over a single lane, needs its
receiver equalisation tuned against whatever is at the other end of the link,
and that tuning is what this command asks for. U-Boot does not do the work
itself: it calls the firmware, which drives the training sequence and reports
whether it succeeded.

Both arguments are read as hexadecimal.

cp id
    which CP to use, counting the COMPHY devices in the order they are bound
    and so in devicetree order: 0 for the first, 1 for the second

comphy id
    which lane of that CP to train, 0 to 5

Only a lane configured as SFI can be trained. Any other lane makes the driver
report that the lane is not configured for SFI and the command fail, as does
a lane number the CP does not have.

Training is worth doing only where the link is up but unreliable, since the
sequence runs against the link partner. It is not part of bringing a board
up: U-Boot configures the lanes from the devicetree during probe, and no
board asks for training as it boots.

Example
-------

The command needs a Marvell board, so these are derived from the code rather
than captured.

Training lane 4 of the first CP, which this board has configured as SFI,
prints nothing::

    => mvebu_comphy_rx_training 0 4
    =>

Naming a CP which does not exist reports the number given::

    => mvebu_comphy_rx_training 2 0
    Couldn't find comphy 2

A lane the CP does not have is refused by the driver, which returns -EINVAL::

    => mvebu_comphy_rx_training 0 9
    RX training failed (err=-22)

Configuration
-------------

The command is only available if CONFIG_CMD_MVEBU_COMPHY_RX_TRAINING=y, which
depends on CONFIG_ARMADA_8K and is not the default. No board enables it in its
defconfig, so it has to be turned on to be used.

CONFIG_MVEBU_COMPHY_SUPPORT provides the driver behind it, which is where the
training function for CP110 lives.

Return value
------------

The return value $? is 0 (true) if the training sequence runs and the
firmware reports success.

It is 1 (false) if there is no misc device at all, if no COMPHY device
matches the CP index given, or if the training sequence fails, which includes
a lane the CP does not have and a lane not configured as SFI.

The usage message is shown unless both arguments are given.

See also
--------

* :doc:`bubt<bubt>` for the other command these boards carry, which burns a
  new boot image onto the flash they boot from
