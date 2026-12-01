.. SPDX-License-Identifier: GPL-2.0-or-later

.. index::
   single: pwm (command)

pwm command
===========

Synopsis
--------

::

    pwm invert <pwm_dev_num> <channel> <polarity>
    pwm config <pwm_dev_num> <channel> <period_ns> <duty_ns>
    pwm enable <pwm_dev_num> <channel>
    pwm disable <pwm_dev_num> <channel>


Description
-----------

The ``pwm`` command is used to access and configure PWM (Pulse Width Modulation)
signals.

Every value is read as decimal, so ``0x10`` is read as 0 rather than 16.

Only the first letter of the sub-command is examined, so ``pwm e 0 0`` enables
the output as ``pwm enable 0 0`` does.

Not every driver supports every operation. The PWM channels of a Chromebook's
embedded controller cannot be inverted, for example, so ``pwm invert`` fails
there with -ENOSYS.

pwm invert
----------

* If the value of ``polarity`` is 0, the default polarity is used.
* If the value of ``polarity`` is 1, the polarity is inverted.

pwm config
----------

Configure the period and duty period in nanoseconds.

pwm enable
----------

Enable output on the configured device and channel.

pwm disable
-----------

Disable output on the configured device and channel.

pwm_dev_num
    Device number of the pulse width modulation device

channel
    Output channel of the PWM device

polarity
    * 0 - Use normal polarity
    * 1 - Use inverted polarity

duty_ns
    Duty period in ns

period_ns
    Period time in ns

Examples
--------

Configure device 0, channel 0 to 20 µs period and 14 µs (that is, 70%) duty period::

    => pwm config 0 0 20000 14000

Enable output on the configured device and channel::

    => pwm enable 0 0

Disable output on the configured device and channel::

    => pwm disable 0 0

Invert the signal on the configured device and channel::

    => pwm invert 0 0 1

Return value
------------

The return value $? is 0 (true) if the operation succeeds and 1 (false) if it
fails: when no device has the given number, when the driver does not support
the operation, or when the device has no such channel. The lines below come
from sandbox, where device 0 is an embedded controller whose output cannot be
inverted, unlike the device of the examples above, and device 1 has three
channels::

    => pwm enable 9 0
    pwm: '9' not found
    Command 'pwm' failed: Error -19
    => pwm invert 0 0 1
    error(-38)
    => pwm config 1 9 20000 14000
    error(-28)

An argument list which matches none of the forms above shows the usage message.

Configuration
-------------

The ``pwm`` command is only available if CONFIG_CMD_PWM=y, which needs
CONFIG_DM_PWM=y.

See also
--------

* :doc:`crosec<crosec>` for the embedded controller which provides the PWM
  channels on a Chromebook
