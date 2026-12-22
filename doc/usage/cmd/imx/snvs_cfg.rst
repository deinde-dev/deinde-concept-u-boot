.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: snvs_cfg (command)

snvs_cfg command
================

Synopsis
--------

::

    snvs_cfg <hp.lock> <hp.secvio_ctl> <lp.lock> <lp.secvio_ctl>
             <lp.tamper_filt_cfg> <lp.tamper_det_cfg> <lp.tamper_det_cfg2>
             <lp.tamper_filt1_cfg> <lp.tamper_filt2_cfg>
             <lp.act_tamper1_cfg> <lp.act_tamper2_cfg> <lp.act_tamper3_cfg>
             <lp.act_tamper4_cfg> <lp.act_tamper5_cfg>
             <lp.act_tamper_ctl> <lp.act_tamper_clk_ctl>
             <lp.act_tamper_routing_ctl1> <lp.act_tamper_routing_ctl2>

Description
-----------

The snvs_cfg command configures the tamper detectors and the security
violation handling of the Secure Non-Volatile Storage (SNVS) block of an
i.MX8QXP part. U-Boot cannot reach those registers directly: they belong to
the system controller, so each write is an RPC to it, which the controller
performs on U-Boot's behalf and refuses once the block has been locked.

All eighteen values are required and all are read as hexadecimal, whether or
not they carry a ``0x`` prefix. They are the registers of the block in the
order the SNVS lays them out, four from the high-power section and fourteen
from the low-power one:

hp.lock, lp.lock
    the lock registers. A bit set here makes the matching register
    write-once until the next power-on reset, so these are written **last**,
    after every other value has been applied.

hp.secvio_ctl, lp.secvio_ctl
    which security violations are acted on, and how the part responds to
    each.

lp.tamper_filt_cfg, lp.tamper_filt1_cfg, lp.tamper_filt2_cfg
    the glitch filters in front of the tamper pins, which reject a pulse
    shorter than the length configured here.

lp.tamper_det_cfg, lp.tamper_det_cfg2
    which tamper detectors are enabled: the external pins and the internal
    ones (voltage, temperature, clock and the counter rollovers).

lp.act_tamper1_cfg to lp.act_tamper5_cfg
    the five active tampers, each of which drives a pattern out of a tamper
    output pin and expects to see it arrive at a tamper input.

lp.act_tamper_ctl, lp.act_tamper_clk_ctl
    which of the five active tampers are running, and the clock they are
    driven at.

lp.act_tamper_routing_ctl1, lp.act_tamper_routing_ctl2
    which tamper input each active tamper's pattern is expected on.

The values are applied in the order the hardware needs rather than the order
they are given: the filters first, then the active tampers, their routing
and their clock, then the active tampers are started, the detectors enabled,
the two security-violation control registers written and the two lock
registers written last. The command stops at the first write the system
controller refuses, so a failure can leave part of the configuration
applied.

Only the registers above are written. The status registers are cleared with
:doc:`snvs_clear_status<snvs_clear_status>`, the DGO registers configured
with
:doc:`snvs_dgo_cfg<snvs_dgo_cfg>` and the pads put into tamper mode with
:doc:`tamper_pin_cfg<tamper_pin_cfg>`; a working tamper setup needs all four,
and the pads have to be configured before the detectors are enabled.

Example
-------

The output is derived from the code rather than captured, since no i.MX8
board is in reach of the test lab.

This is the default configuration built into U-Boot, which enables the
analogue tampers and the counter rollovers, leaves the active tampers off
and locks the block::

    => snvs_cfg 1f0703ff 3000007f 1f0003ff 36 0 76 0 0 0 0 0 0 0 0 0 0 0 0
    =>

Nothing is printed when every write is accepted. A write the system
controller refuses reports::

    => snvs_cfg 1f0703ff 3000007f 1f0003ff 36 0 76 0 0 0 0 0 0 0 0 0 0 0 0
    Failed to set secvio configuration

which is the usual answer once the lock registers have been written, since
the block then refuses further changes until the part is power-cycled.

Configuration
-------------

The command is available if CONFIG_IMX_SNVS_SEC_SC=y, which i.MX8QXP boards
alone can set. With CONFIG_IMX_SNVS_SEC_SC_AUTO=y the configuration compiled
into arch/arm/mach-imx/imx8/snvs_security_sc.c is applied at boot as well,
and the commands are then mostly of use for inspecting what that left behind.

Return value
------------

The return value $? is 0 (true) when every register has been written. On a
failure it is the system controller's own error number rather than 1, since
the command passes that number straight back.

Giving any number of arguments but eighteen shows the usage message.

See also
--------

* :doc:`boottype<boottype>` for the other i.MX8 command which asks the system
  controller about the part
* :doc:`snvs_dgo_cfg<snvs_dgo_cfg>` for the analogue side of the tamper pins,
  which has to be configured as well
* :doc:`tamper_pin_cfg<tamper_pin_cfg>` for putting a pad into tamper mode
* :doc:`snvs_clear_status<snvs_clear_status>` for clearing the status a
  tamper leaves behind
* :doc:`snvs_sec_status<snvs_sec_status>` for reading back everything the
  four configuration commands have set
