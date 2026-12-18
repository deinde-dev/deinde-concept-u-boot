.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: kbd (command)

kbd command
===========

Synopsis
--------

::

    kbd

Description
-----------

The kbd command reads the six buttons of a Boundary Devices Nitrogen6X or
SABRE Lite board and reports which of them are held down. It takes no
argument.

Each button is wired to a GPIO which reads low while the button is pressed,
and each has a one-character name. The pins are given here as bank and
offset, in the form IMX_GPIO_NR() takes them:

======== ========= =========
Button   Pin       Character
======== ========= =========
back     2, 2      B
home     2, 4      H
menu     2, 1      M
search   2, 3      S
volup    7, 13     V
voldown  4, 5      v
======== ========= =========

The command prints nothing. It sets the *keybd* variable to the characters
of the buttons which are down, in the order of the table above, so two
buttons give a two-character value and no button at all gives an empty one.
The return value says whether anything is pressed, which is what makes the
command useful in a script.

The same buttons are read at boot when CONFIG_USE_PREBOOT is enabled, and
there the board code matches them against the environment rather than
setting *keybd*: *magic_keys* lists a character per combination to look for,
``key_magic<c>`` holds the exact key string of combination *c*, and
``key_cmd<c>`` the command to run, which the board code puts into *preboot*.
That match uses the same order and the same characters, so *kbd* is the way
to find out what to write into a ``key_magic<c>`` variable.

Example
-------

With nothing pressed::

    => kbd
    => echo $?
    1
    => printenv keybd
    keybd=

With the back and volume-up buttons held down::

    => kbd
    => echo $?
    0
    => printenv keybd
    keybd=BV

So a script can wait for a button and act on it::

    => if kbd; then echo pressed $keybd; fi
    pressed BV

Configuration
-------------

The command is built on every Nitrogen6X and SABRE Lite build; it has no
CONFIG of its own.

Return value
------------

The return value $? is 0 (true) if at least one button is down and 1
(false) if none is, which is the opposite way round from most commands and
is what lets *kbd* be used as the condition of an :doc:`if<../if>`.

See also
--------

* :doc:`button<../button>` for buttons which the devicetree describes, which
  is how a board written today would do this
* :doc:`gpio<../gpio>` for reading the pins behind these buttons directly
