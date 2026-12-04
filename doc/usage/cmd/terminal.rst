.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: terminal (command)

terminal command
================

Synopsis
--------

::

    terminal <dev>

Description
-----------

The *terminal* command connects the console to another input/output device, so
that anything typed goes to that device and anything the device sends is shown
on the console. It provides a simple version of the `cu` program, with no
special processing of characters, which is enough to talk to a board on a
second serial port.

dev
    Name of the device to connect to, as shown by :doc:`coninfo<coninfo>`. Only
    a device which is registered with the stdio layer can be named, so with
    driver-model serial a port which has never been probed is not available.

Press ``~.`` (tilde followed by period) to leave the terminal and return to
U-Boot. The tilde is held back until the next character arrives, so a tilde
which is part of the data is passed through once the character after it is
seen. ``[u-boot]`` is shown when a tilde is pressed, as a reminder that the
next period ends the session.

The command does not return until ``~.`` is pressed, so it cannot be used in a
script.

Example
-------

Sandbox has no second serial port, so this example uses the null device, which
accepts characters and discards them::

    => coninfo
    List of available devices

    Device  File               Uclass
    |-- sandbox_serial (IO)    serial
    |-- cros-ec-keyb (I)       keyboard
    |   |-- stdin
    |-- serial (IO)
    |   |-- stdin
    |   |-- stdout
    |   |-- stderr
    |-- nulldev (IO)
    |-- nc (IO)
    |-- vidconsole (O)         vidconsole0
    |   |-- stdout
    |   |-- stderr
    => terminal nulldev
    Entering terminal mode for port nulldev
    Use '~.' to leave the terminal and get back to u-boot
    [u-boot]~.
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_TERMINAL=y.

Return value
------------

The return value $? is 0 (true) once the terminal is left. It is 1 (false),
with the usage message shown, if no device is named or the device does not
exist.

See also
--------

* :doc:`coninfo<coninfo>` for the devices which can be named
* :doc:`conitrace<conitrace>` for the codes the console input sends, rather
  than passing them to another device
