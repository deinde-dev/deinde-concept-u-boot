.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: draco_led (command)

draco_led command
=================

Synopsis
--------

::

    draco_led <state>

Description
-----------

The draco_led command drives the LEDs of a Siemens AM335x board to one of two
sets of levels, the ones they show at start-up and the ones they show while
the board is doing something special, which on these boards means being
upgraded over DFU. Which LEDs there are, and what each shows in either state,
is described by the environment rather than by the board code, so the same
command serves boards with different LEDs.

state
    0 for the start-up levels, anything else for the special levels. The
    number is read as C would read it, so 0x0 is also the start-up state

The LEDs are listed in the *led0* to *led9* environment variables, each of
the form::

    <pin>,<startup>,<special>

where *pin* is the GPIO to drive and the other two are the levels to drive it
to in each of the two states. The command reads the variables in order and
stops at the first one which is not set, so a gap in the numbering hides
everything after it.

A definition which does not have exactly two commas is skipped, as is one
whose pin number is above 128 or whose fields are longer than four
characters. Nothing is said about a definition which is skipped, and the
command carries on with the next one.

Each pin named is requested and driven as an output, and is not released
afterwards, so it keeps the level it was given.

Example
-------

Two LEDs which are off at start-up and lit during an upgrade::

    => setenv led0 103,0,1
    => setenv led1 104,0,1
    => draco_led 1
    => draco_led 0

The command prints nothing in either case. Giving it no state, or more than
one, shows the usage message::

    => draco_led
    draco_led - Set LEDs defined in environment

    Usage:
    draco_led <0|1>

The boards use the command in their default environment: on the draco boards
and pxm2, *preboot* is 'draco_led 0', so the start-up levels are set before
the prompt appears, and on all of them *dfu_args* lights the special levels
around the dfu command and puts the start-up ones back afterwards.

Configuration
-------------

The command is built with the common Siemens AM335x board code, outside xPL,
so every board which uses that code has it: draco-thuban_defconfig,
draco-rastaban_defconfig, draco-etamin_defconfig, pxm2_defconfig and
rut_defconfig. There is no CONFIG option of its own.

Return value
------------

The return value $? is 0 (true) when the LEDs have been set, which includes
the case where the environment describes none at all. It is 1 (false) when
the command is given anything but a single state, which it reports with the
usage message.

See also
--------

* :doc:`dfubutton<dfubutton>` for the button which asks for the upgrade the
  special levels show
* :doc:`testwdt<testwdt>` for another command the same board code provides
* :doc:`led<../led>` for the generic LED command, which drives the LEDs a
  board describes in its devicetree
* :doc:`gpio<../gpio>` for driving one of the pins by hand
