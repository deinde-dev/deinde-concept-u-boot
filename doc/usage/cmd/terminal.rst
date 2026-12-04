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
    Name of the device to connect to, as shown by :doc:`coninfo<coninfo>`.
    With driver-model serial this can also be the name of a serial port which
    has not been used yet, as shown by :doc:`dm uclass serial<dm>`; the port is
    probed first, which adds it to the console devices.

Press ``~.`` (tilde followed by period) to leave the terminal and return to
U-Boot. The tilde is held back until the next character arrives, so a tilde
which is part of the data is passed through once the character after it is
seen. ``[u-boot]`` is shown when a tilde is pressed, as a reminder that the
next period ends the session.

The command does not return until ``~.`` is pressed, so it cannot be used in a
script.

Example
-------

Sandbox's test devicetree has a loopback port, ``serial-loop``, whose output
comes back as its input, so whatever is typed is shown as it returns from the
port. The port is not in use until the terminal connects to it::

    $ ./u-boot -d arch/sandbox/dts/test.dtb
    ...
    => terminal serial-loop
    Entering terminal mode for port serial-loop
    Use '~.' to leave the terminal and get back to u-boot
    hello[u-boot]~.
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
