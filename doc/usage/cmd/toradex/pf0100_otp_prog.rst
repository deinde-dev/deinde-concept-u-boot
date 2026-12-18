.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pf0100_otp_prog (command)

pf0100_otp_prog command
=======================

Synopsis
--------

::

    pf0100_otp_prog

Description
-----------

The pf0100_otp_prog command programs the one-time-programmable memory of the
PF0100 power-management chip on an Apalis or Colibri iMX6 module, so that the
chip comes up with the voltages and the power-up order the module needs
without software having to set them. It is run once on the production line,
and it needs the module to be in a programming fixture: the programming
voltage is switched by EXT_IO1, a pin which is brought out to the module's
connector.

The command reports what it finds on the chip first, which is what
pmic_init() shows as the board starts up as well: the device and revision
IDs read over I2C bus 1 at address 0x08, and whether the memory is
programmed. The last of those is read from the three power-on-reset fuse
bits, so a chip which has some of them is reported as being in an undefined
state rather than as programmed.

The memory has an error-correcting code over it, and the command warns about
what that code reports before going any further:

* corrections made in banks 1 to 5, or in banks 6 to 10, which are warnings
  only
* uncorrectable bits in either group, which is reported as an error and
  means the chip cannot be relied on

None of those stops the command. A chip whose memory is already fully
programmed does stop it, since the memory cannot be written twice.

The data written is generated from the spreadsheet Toradex's PMIC programmer
uses, and is held in the board's own pf0100_otp.inc as a list of I2C writes,
delays and changes to the programming voltage, which the command replays in
order.

This cannot be undone.

Example
-------

The output is derived from the code rather than captured, since these
modules cannot be run in a test lab. The device and revision IDs are
whatever the chip reports, so the ones here show the form rather than a
particular part.

On a chip which has not been programmed::

    => pf0100_otp_prog
    Programming PMIC OTP...PMIC:  device id: 0x10, revision id: 0x11, not programmed
    done.
    =>

On one which has::

    => pf0100_otp_prog
    Programming PMIC OTP...PMIC:  device id: 0x10, revision id: 0x11, programmed
    PMIC already programmed, exiting
    failed.
    =>

Where the chip does not answer on the bus at all. The message comes twice
because the command looks the chip up once to report on it and again to
write to it::

    => pf0100_otp_prog
    Programming PMIC OTP...PMIC:  failed to get device for PMIC at address 0x8
    failed to get device for PMIC at address 0x8
    failed.
    =>

Note the first line of each of these runs on, the command's own message
having no newline at the end of it.

Configuration
-------------

The command is available when CONFIG_TDX_CMD_IMX_MFGR=y, which is the default
on the Apalis iMX6 and Colibri iMX6 modules and is offered nowhere else. It
reaches the chip through the I2C uclass and switches the programming voltage
through a GPIO, so it needs CONFIG_DM_I2C=y and CONFIG_DM_GPIO=y, which both
modules have.

Return value
------------

The return value $? is 0 (true), reported as *done.*, when the whole list has
been written.

It is 1 (false), reported as *failed.*, when the chip is already programmed,
when it cannot be found on the bus, and when any of the writes fails, the
last of which also names the register and the value.

Any argument at all shows the usage message, the command taking none.

See also
--------

* :doc:`mfgr_fuse<mfgr_fuse>` for the i.MX 6 boot fuses, which the same
  production step programs
* :doc:`cfgblock<cfgblock>` for the module's production data
* :doc:`i2c<../i2c>` for reaching the same chip register by register
* :doc:`pmic<../pmic>` for the power-management chips driver model knows
  about, which this command does not use
