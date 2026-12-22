.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: snvs_dgo_cfg (command)

snvs_dgo_cfg command
====================

Synopsis
--------

::

    snvs_dgo_cfg <tamper_offset_ctl> <tamper_pull_ctl> <tamper_ana_test_ctl>
                 <tamper_sensor_trim_ctl> <tamper_misc_ctl>
                 <tamper_core_volt_mon_ctl>

Description
-----------

The snvs_dgo_cfg command configures the analogue side of the tamper pins of
an i.MX8QXP part. The DGO (Digital Glue) registers sit beside the SNVS block
and hold what the pins themselves do rather than what the detectors make of
them: whether a pin is pulled up or down, whether the analogue tamper
circuit is powered, and the trim of the voltage and temperature sensors.
They are reached through the system controller, like the SNVS registers
themselves.

All six values are required and all are read as hexadecimal, whether or not
they carry a ``0x`` prefix:

tamper_offset_ctl
    the offset applied to the analogue tamper comparator.

tamper_pull_ctl
    the pull-up or pull-down on each tamper pin. A passive tamper expecting
    the line at ground is pulled up, and one expecting VCC is pulled down, so
    that cutting the line is what the detector sees.

tamper_ana_test_ctl
    powers the analogue tamper circuit up. Without this the passive and
    active tampers detect nothing, whatever the SNVS detectors are set to.

tamper_sensor_trim_ctl
    the trim of the voltage and temperature sensors feeding the internal
    tamper detectors.

tamper_misc_ctl
    the miscellaneous control register, whose top bit locks the DGO against
    further writes. It is written **last** for that reason.

tamper_core_volt_mon_ctl
    the core voltage monitor.

The values are applied in the order above except for tamper_misc_ctl, which
is moved to the end so that locking the DGO does not reject the other five
writes. The command stops at the first write the system controller refuses,
so a failure can leave part of the configuration applied.

This command covers the pins' analogue behaviour alone. The detectors which
act on them are configured with :doc:`snvs_cfg<snvs_cfg>`, and the pads
themselves have to be switched to their tamper function with
:doc:`tamper_pin_cfg<tamper_pin_cfg>` before any of this has an effect.

Example
-------

The output is derived from the code rather than captured, since no i.MX8
board is in reach of the test lab.

This is the default configuration built into U-Boot, which locks the DGO and
leaves the analogue tamper circuit off::

    => snvs_dgo_cfg 0 0 0 0 80000000 0
    =>

Nothing is printed when every write is accepted. This is the configuration
for a passive tamper expecting VCC on the line, which pulls ET1 down and
powers the analogue circuit up before locking::

    => snvs_dgo_cfg 0 1 20000000 0 80000000 0
    =>

A write the system controller refuses reports::

    => snvs_dgo_cfg 0 1 20000000 0 80000000 0
    Failed to set dgo configuration

which is the usual answer once the DGO has been locked, since it then refuses
further changes until the part is power-cycled.

Configuration
-------------

The command is available if CONFIG_IMX_SNVS_SEC_SC=y, which i.MX8QXP boards
alone can set.

Return value
------------

The return value $? is 0 (true) when every register has been written. On a
failure it is the system controller's own error number rather than 1, since
the command passes that number straight back.

Giving any number of arguments but six shows the usage message.

See also
--------

* :doc:`snvs_cfg<snvs_cfg>` for the detectors which act on these pins
* :doc:`tamper_pin_cfg<tamper_pin_cfg>` for putting a pad into tamper mode
* :doc:`snvs_clear_status<snvs_clear_status>` for clearing the status a
  tamper leaves behind
* :doc:`snvs_sec_status<snvs_sec_status>` for reading the DGO registers back
