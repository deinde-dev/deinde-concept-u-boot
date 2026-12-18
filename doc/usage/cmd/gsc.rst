.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: gsc (command)

gsc command
===========

Synopsis
--------

::

    gsc
    gsc sleep <secs>
    gsc hwmon
    gsc wd-disable
    gsc thermal [enable [<temp>] | disable]

Description
-----------

The gsc command reaches the Gateworks System Controller, a microcontroller
fitted to Gateworks boards which holds the board alive between power cycles.
It drives the power sequencing, a boot watchdog, a real-time clock, a set of
analogue-to-digital converters which measure the board's voltages,
temperature and fan, and on later versions a thermal protection circuit which
powers the board down when it gets too hot.

The controller sits on I2C and is reached through the misc uclass, so this
command is available only where the devicetree describes a 'gw,gsc' device.
U-Boot uses the controller during boot as well: the boot watchdog is
disabled from SPL on boards which do not want it, and the model and serial
number shown by the board come from the EEPROMs behind it.

gsc
~~~

With no sub-command the controller reports itself: its version, the firmware
version and CRC, the cause of the last reset, and the state of the boot
watchdog or of thermal protection, depending on the version. The time held
by the controller's real-time clock follows, and then whatever the board
chooses to add through board_gsc_info() — for the Venice boards that is the
model, serial number and manufacturing date held in the board EEPROMs.

gsc sleep
~~~~~~~~~

This powers the board down for *secs* seconds. The controller holds the
power off for that time and then starts the board again, so the command does
not return in the usual sense: the next thing seen on the console is a fresh
boot.

gsc hwmon
~~~~~~~~~

This shows each channel of the hardware monitor, taking the channel list from
the 'adc' subnode of the controller in the devicetree. Each channel has a
label, a register and a mode which says how to read the value, so the list
differs from one board to the next. A channel is shown as a temperature in
degrees Celsius, a voltage, or a fan speed in revolutions per minute.

gsc wd-disable
~~~~~~~~~~~~~~

This disables the boot watchdog, which the controller otherwise uses to
restart the board when U-Boot fails to reach Linux. It also clears the
boot-check flag, so the next boot is not counted as a failure.

gsc thermal
~~~~~~~~~~~

This shows the thermal protection setting, and with *enable* or *disable*
changes it. A temperature given with *enable* sets the point at which the
controller powers the board down, clamped to the 72C to 122C the hardware
allows and rounded down to the nearest 2C. Thermal protection is a feature of
version 3 of the controller with firmware newer than version 52; on anything
older the sub-command shows the usage message.

secs
    number of seconds to sleep, in decimal

temp
    temperature in degrees Celsius at which to power the board down

Example
-------

This is from an imx8mp-venice board, so the lines after the real-time clock
come from the Venice board code. The output is derived from the code rather
than captured, since these boards cannot be run in a test lab::

    => gsc
    GSCv3   : v62 0x1fa6 RST:VIN Thermal protection:enabled at 96C
    RTC     : 2024-05-17  13:42:09 UTC
    Model   : GW74xx-SP488-A
    Serial  : 1234567
    MFGDate : 07-03-2023

This shows the hardware monitor of the same board::

    => gsc hwmon
    temp    : 42.1C
    vdd_bat : 3.052V
    fan_tach: 0rpm
    vdd_vin : 24.123V
    vdd_dram: 1.104V
    vdd_3p3 : 3.296V

Configuration
-------------

The command is only available if CONFIG_GATEWORKS_SC=y and CONFIG_DM_I2C=y.
The option is selected by the Gateworks boards rather than set by hand, and
there is no separate option for the command. Without driver-model I2C the
driver provides only its boot-time functions and no command.

Return value
------------

The return value $? is 0 (true) if the sub-command does its work. It is 1
(false), with the usage message shown, if the sub-command is not one of those
listed, if its arguments are missing, if the controller cannot be found, or
if the controller reports an error — the command shows the usage message for
a failure of any kind.

See also
--------

* :doc:`misc<misc>` for reaching the controller's registers directly
* :doc:`wdt<wdt>` for watchdogs which U-Boot drives itself, rather than the
  boot watchdog in the controller
* :doc:`temperature<temperature>` for temperature sensors which have a
  driver-model driver
* :doc:`econfig<gateworks/econfig>` for the peripheral-configuration bits in
  the board EEPROM of a Ventana board
* :doc:`fsa<gateworks/fsa>` for the EEPROMs of a Flexible Socket Adapter
  plugged into a Venice board
