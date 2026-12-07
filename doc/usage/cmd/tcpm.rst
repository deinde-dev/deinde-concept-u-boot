.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: tcpm (command)

tcpm command
============

Synopsis
--------

::

    tcpm dev [devnum]
    tcpm info
    tcpm list

Description
-----------

The tcpm command is used to control USB-PD controllers, also known as TypeC
Port Manager (TCPM).

The 'tcpm dev' command shows the current TCPM device, or selects a new one.
The command remembers the device, so 'tcpm info' works on whichever device was
selected last.

    devnum
        device number to select

The 'tcpm info' command displays the current state of the device.

The 'tcpm list' command displays the list of available devices. Each is probed
as it is listed, so the status column shows why a device which is present in
the devicetree is not usable.

Example
-------

The list of available devices can be shown with the 'tcpm list' command::

    => tcpm list
    | ID | Name                            | Parent name         | Parent uclass @ seq
    |  0 | usb-typec@22                    | i2c@feac0000        | i2c @ 4 | status: 0

The current device can be shown or selected with the 'tcpm dev' command. Until
one is selected there is none to show, so the command shows its usage message::

    => tcpm dev
    TCPM device is not set!

    tcpm - TCPM sub-system

    Usage:
    tcpm list          - list TCPM devices
    tcpm dev [ID]      - show or [set] operating TCPM device
    tcpm info          - dump information
    => tcpm dev 0
    dev: 0 @ usb-typec@22
    => tcpm dev
    dev: 0 @ usb-typec@22

The 'tcpm info' command then displays the state of that device::

    => tcpm info
    Orientation: normal
    PD Revision: rev3
    Power Role:  sink
    Data Role:   device
    Voltage:     20.000 V
    Current:      2.250 A

Where no power is being delivered, the state machine's own state is shown
instead::

    => tcpm info
    TCPM State: SNK_UNATTACHED

Configuration
-------------

The tcpm command is only available if CONFIG_CMD_TCPM=y.

Return value
------------

The return value $? is 0 (true) if the command succeeds. It is 1 (false) if
the device named by 'tcpm dev' cannot be found, if no device has been selected
when 'tcpm dev' or 'tcpm info' is used, or if any device fails to probe while
'tcpm list' is listing them.

See also
--------

* :doc:`usb<usb>` for the USB host side of a Type-C port, which this command
  does not touch
* :doc:`i2c<i2c>` for the bus most Type-C port controllers sit on
* :doc:`dm<dm>` for the drivers and uclasses behind the devices 'tcpm list'
  shows
