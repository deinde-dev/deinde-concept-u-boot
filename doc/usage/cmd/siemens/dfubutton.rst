.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: dfubutton (command)

dfubutton command
=================

Synopsis
--------

::

    dfubutton

Description
-----------

The dfubutton command reads the DFU button of a Siemens draco board and
reports whether it is held down, so that a boot script can start
:doc:`dfu<../dfu>` when the operator asks for it. The state is returned as
the command's result; the command prints nothing at all, whatever arguments
it is given.

Two pins are read and their states are combined with a logical or, so the
command reports a button down when either of them is. They are named by the
*button_dfu0* and *button_dfu1* environment variables, as numbers which
simple_strtoul() parses, and each falls back on GPIO 27, the board's own DFU
button, when its variable is not set. Where neither is set, that one pin is
therefore read twice. Unlike :doc:`usrbutton<usrbutton>` the command says
nothing about the fallback. A number is truncated to eight bits before it is
used and anything above 128 then falls back on the same pin, so 300 is read
as pin 44 and 200 as pin 27.

Each pin is requested as an input, read and released again, so neither is
left claimed.

Example
-------

The command prints nothing, so a script reads the result from $?. The button
is not held down here::

    => dfubutton
    => echo $?
    0

Holding it down::

    => dfubutton
    => echo $?
    1

A script branches on that result. The boards' default environment has a
*dfu_start* variable which sets the DFU arguments up, lights the LEDs and
runs the dfu command, so a script which offers DFU on the button reads::

    if dfubutton; then run nand_boot; else run dfu_start; fi

Configuration
-------------

The command is built where the board header defines BOARD_DFU_BUTTON_GPIO,
which is the three draco boards: draco-thuban_defconfig,
draco-rastaban_defconfig and draco-etamin_defconfig, each giving pin 27. The
pxm2 and rut boards share the same AM335x board code but define no button, so
they do not have the command. There is no CONFIG option of its own.

Return value
------------

The return value $? is the state of the buttons: 1 when either is held down
and 0 when neither is. This is the other way round from most commands, where
0 means success.

See also
--------

* :doc:`draco_led<draco_led>` for the LEDs which the same boards show DFU
  mode with
* :doc:`testwdt<testwdt>` for another command the same board code provides
* :doc:`dfu<../dfu>` for the device-firmware-upgrade mode the button asks for
* :doc:`usrbutton<usrbutton>` for the Capricorn boards' equivalent, which can
  print the state as well as return it
* :doc:`button<../button>` for the generic button command, which reads the
  buttons a board describes in its devicetree
