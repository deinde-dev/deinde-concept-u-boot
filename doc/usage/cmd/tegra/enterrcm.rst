.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: enterrcm (command)

enterrcm command
================

Synopsis
--------

::

    enterrcm

Description
-----------

The enterrcm command resets a Tegra device into RCM (recovery mode), in which
the boot ROM waits for code to be downloaded over USB and, on some devices,
programmed into flash. It takes no arguments.

The command sets the force-recovery flag in the PMC scratch register which
the boot ROM reads, then disables interrupts and resets the CPU. That
register is in the always-on power domain, so the flag survives the reset.
The command therefore does not return.

A development board normally enters RCM by holding a force-recovery button
down while the CPU is reset, but not every board has such a button; the
Compulab Trimslice is one which does not. This command provides the same
thing from software, which is also useful where the board is reached only
over its serial console, with no way to press a button.

Example
-------

::

    => enterrcm
    Entering RCM...

The board resets a moment later and the boot ROM then waits for a download,
so U-Boot prints nothing more. A host connected to the device's USB port
sees the APX device appear in ``lsusb``, after which a tool such as
fusee-tools or tegrarcm can load a bootloader into RAM.

Configuration
-------------

The command is only available if CONFIG_CMD_ENTERRCM=y, which is the default
on every Tegra board.

Return value
------------

The command resets the board, so it returns nothing. If an argument is given
it shows its usage message instead and the return value $? is set to 1
(false).

See also
--------

* :doc:`reset<../reset>` for resetting the board without asking for recovery
  mode
* :doc:`ebtupdate<ebtupdate>` for updating the bootloader from U-Boot itself,
  on a device which has been re-crypted
* :doc:`../../../board/htc/endeavoru` for an example of loading U-Boot into a
  device which is in RCM
