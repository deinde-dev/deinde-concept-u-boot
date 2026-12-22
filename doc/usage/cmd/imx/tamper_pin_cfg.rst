.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: tamper_pin_cfg (command)

tamper_pin_cfg command
======================

Synopsis
--------

::

    tamper_pin_cfg <pad> <value>

Description
-----------

The tamper_pin_cfg command configures one pad of an i.MX8QXP part as a tamper
pin. The ten tamper signals of the SNVS block — five outputs and five inputs
— are alternate functions of the CSI pads, so a pad has to be switched to
that function before the SNVS detectors can see anything on it. The pad
belongs to the system controller, so the command asks it to make the change.

pad
    the pad number, in **decimal**. These are the SC_P_* numbers from
    include/dt-bindings/pinctrl/pads-imx8qxp.h: 136 to 145 are SC_P_CSI_D00
    to SC_P_CSI_D07, SC_P_CSI_HSYNC and SC_P_CSI_VSYNC, which carry
    Tamp_Out0 to Tamp_Out4 and Tamp_In0 to Tamp_In4 in that order.

value
    the pad's configuration word, in hexadecimal. The fields are those of
    arch/arm/include/asm/arch-imx8/iomux.h: bits 29 to 27 select the mux
    mode, which is 3 for the tamper function; bits 26 and 25 the pad
    configuration, 1 for open drain on a tamper output and 2 for open drain
    with the input buffer on for a tamper input; bits 24 and 23 the isolation
    latch; bits 6 and 5 the pull, 3 for none; and the bottom bits the drive
    strength.

    Bits 31 and 30, which enable the interface mux and the general-purpose
    function, are set by the command itself, so they need not be given.

One pad is configured per call, where the configuration applied at boot
covers the whole list at once.

A tamper pin needs the rest of the SNVS set up as well: the analogue side
with :doc:`snvs_dgo_cfg<snvs_dgo_cfg>` and the detectors with
:doc:`snvs_cfg<snvs_cfg>`. The pads come first, since a detector enabled on a
pad still in its default function sees nothing.

Example
-------

The output is derived from the code rather than captured, since no i.MX8
board is in reach of the test lab.

This configures SC_P_CSI_D05, which carries Tamp_In0, as a passive tamper
input: mux mode 3, open drain with the input buffer on, no pull::

    => tamper_pin_cfg 141 1c000060
    =>

Nothing is printed when the system controller accepts the change. The
matching active tamper output, SC_P_CSI_D00, is open drain without the input
buffer::

    => tamper_pin_cfg 136 1a000060
    =>

A pad the system controller will not let U-Boot touch, because it has been
assigned to another partition or because the number is not a pad at all,
reports::

    => tamper_pin_cfg 999 1c000060
    Failed to set pad configuration

Configuration
-------------

The command is available if CONFIG_IMX_SNVS_SEC_SC=y, which i.MX8QXP boards
alone can set.

Return value
------------

The return value $? is 0 (true) when the pad has been configured. On a
failure it is the system controller's own error number rather than 1, since
the command passes that number straight back.

Giving any number of arguments but two shows the usage message.

See also
--------

* :doc:`snvs_cfg<snvs_cfg>` for the detectors which watch these pins
* :doc:`snvs_dgo_cfg<snvs_dgo_cfg>` for their analogue configuration
* :doc:`pinmux<../pinmux>` for the generic way of showing a pad's function,
  which says nothing about these pads: the i.MX8 pinctrl driver implements
  set_state() alone, so it has no per-pin operations for that command to use
* :doc:`snvs_sec_status<snvs_sec_status>` for reading back the pads this
  command has configured
