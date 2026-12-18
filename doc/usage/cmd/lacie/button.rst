.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: button (command, LaCie)

button command
==============

This page is about the *button* command of the LaCie boards, which reads one
fixed GPIO pin. It is a different command from the generic
:doc:`button<../button>`, which lists the buttons a board's devicetree
describes; a LaCie board has the one here instead.

Synopsis
--------

::

    button

Description
-----------

The button command reads the front-panel button of a LaCie network-storage
board and reports whether it is held down. It takes no argument and prints
nothing: the answer is the return value alone, which is what lets the
command be used as the condition of a script.

Two boards define it, each reading its own pin of the Kirkwood GPIO
controller through the legacy kw_gpio_get_value() rather than through a
driver:

========================================= ===== =============== ===========
Board                                      Pin   Named           Active
========================================= ===== =============== ===========
net2big_v2, d2net_v2                       34    push button     low
netspace_v2 and its four relatives         32    button          high
========================================= ===== =============== ===========

The 2Big board's pin reads low while its button is pressed, so the command
inverts it; the Network Space boards' pin reads high. Either way the
command reports 1 for a button which is down and 0 for one which is up.
The second row covers netspace_v2, inetspace_v2, netspace_lite_v2,
netspace_max_v2 and netspace_mini_v2, which share one board file.

Note that this is the opposite way round from most commands, and from the
generic button command: a pressed button makes the command *fail*. So a
script tests for the button with an *else* branch, or compares *$?* against
1.

Example
-------

The output below is derived from the code rather than captured, since
nothing in the tree can run these boards.

With the button up::

    => button
    => echo $?
    0

and while it is held down::

    => button
    => echo $?
    1

Waiting for the button at boot, to start a recovery image rather than the
usual one::

    => if button; then run bootcmd; else run recoverycmd; fi

The command takes no argument, so anything after it shows the usage
message::

    => button status
    button - Return GPIO button status 0=off 1=on

    Usage:
    button

Configuration
-------------

The command has no CONFIG of its own. It is built whenever
CONFIG_KIRKWOOD_GPIO is enabled, which every defconfig of these boards
does.

Return value
------------

The variable *$?* takes the following values

+---+----------------------------------------+
| 0 | the button is up                       |
+---+----------------------------------------+
| 1 | the button is down                     |
+---+----------------------------------------+
| 1 | the usage message is shown, for any    |
|   | argument                               |
+---+----------------------------------------+

A button which is down cannot be told apart from a wrong argument by the
return value, since both give 1. Only the first prints nothing.

See also
--------

* :doc:`button<../button>` for the buttons a board's devicetree describes,
  which is how a board written today would do this and which reports the
  opposite values
* :doc:`kbd<../boundary/kbd>` for another board's fixed list of buttons,
  read as a single keypress
* :doc:`gpio<../gpio>` for the pins behind these buttons, where the board
  has a driver-model GPIO driver
