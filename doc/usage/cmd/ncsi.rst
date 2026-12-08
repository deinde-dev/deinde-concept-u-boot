.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: ncsi (command)

ncsi command
============

Synopsis
--------

::

    ncsi

Description
-----------

The ncsi command configures the attached network controller over NC-SI, the
Network Controller Sideband Interface, which lets a management controller
share a port of the host's NIC. Such a port has no PHY of its own: the
controller owns it, and the board has to ask for a channel to be enabled
before it can send or receive anything.

The command selects the package, discovers its channels, picks the first one
which reports a link and sets the board's MAC address on it. The messages it
prints come from the NC-SI driver rather than from the command. It takes no
arguments: there is nothing to choose, since only one package is probed.

U-Boot does all of this by itself before the first network operation on an
NC-SI port, so the command is for configuring the channel on its own, or
again after the controller has asked for re-configuration.

The port is described as NC-SI in the devicetree:

.. code-block:: none

    &mac0 {
            phy-mode = "NC-SI";
    };

Example
-------

This configures a channel on the NC-SI port of a management controller::

    => ncsi
    NCSI: probing channels
    NCSI: configuring channel 0
    NCSI: configuration done!

A port which is not using NC-SI has nothing for the command to do::

    => ncsi
    Device not configured for NC-SI

Return value
------------

The return value $? is set to 0 (true) if a channel is up and to 1 (false) if
it is not, either because the port is not using NC-SI or because discovery
found no channel with a link.

Configuration
-------------

The command is only available if CONFIG_CMD_NCSI=y, which needs
CONFIG_PHY_NCSI=y for the driver which does the work.

See also
--------

* :doc:`mii<mii>` for the registers of an ordinary PHY, which an NC-SI port
  does not present
* :doc:`mdio<mdio>` for reaching those registers over the MDIO bus
* :doc:`net<net>` for listing the interfaces and their statistics
* :doc:`ping<ping>` for checking the port, which configures NC-SI itself if
  no channel is up
