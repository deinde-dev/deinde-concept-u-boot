.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsa (command)

fsa command
===========

Synopsis
--------

::

    fsa dev [<dev>]
    fsa gpio
    fsa gpio <offset>
    fsa gpio <offset> <name> <input|output-low|output-high>
    fsa gpio <offset> ""
    fsa description [<description>]
    fsa overlay [<overlay>]

Description
-----------

The fsa command reads and writes the EEPROMs of a Flexible Socket Adapter, a
card plugged into a Gateworks Venice board. Each adapter carries two EEPROMs:
a board EEPROM written at the factory, holding the model, serial number,
manufacturing date and the number of GPIO descriptors the adapter has, and a
user EEPROM holding a description, a devicetree-overlay suffix and the
descriptors themselves. Every sub-command but *dev* works on the adapter
which *dev* has selected.

A GPIO descriptor names one of the adapter's signals and says how U-Boot
should drive it. The signals come from two places: the first ones are the
pins of the socket itself, driven by the SoC, and the rest belong to a port
expander on the adapter. U-Boot applies the descriptors at boot, requesting
each configured signal as *fsa<n>_<name>*, and ft_board_setup() copies the
names into the gpio-line-names property of the controller, so that Linux
sees them too.

The adapters are found through the devicetree aliases fsa1 to fsa4, each
naming the I2C bus the adapter sits on; the EEPROMs are the eeprom@54 and
eeprom@55 subnodes of that bus. None of the in-tree Venice devicetrees has
such an alias, so the command reports no adapter unless the board is given a
devicetree which describes one.

Writing is immediate: *description*, *overlay* and the setting forms of
*gpio* write the user EEPROM as soon as they are given a value, and there is
no separate save step.

fsa dev
~~~~~~~

With no argument this lists every adapter it can detect, each by its number,
model and description, and then shows the one which is selected. With a
number it selects that adapter, which stays selected until another command
chooses a different one. Either way the selected adapter is shown in full:
its model, description, overlay and descriptors.

fsa gpio
~~~~~~~~

With no argument this shows every descriptor of the selected adapter, each by
its index. A socket signal is shown as *fsa_gpio<n>*, counted from 1, and a
port-expander signal as *gpio@<addr>_<offset>*, followed by the name and the
configuration. The expander's signals are only listed if the expander itself
answered on the I2C bus.

With an offset it shows that one descriptor, and with a name and a
configuration it writes it. A descriptor is erased by giving an empty name,
and one the factory marked NC cannot be altered at all.

fsa description
~~~~~~~~~~~~~~~

With no argument this shows the selected adapter's details, which include the
description. With a string it writes that string to the user EEPROM first.
The description is 31 characters at most and anything longer is truncated.

fsa overlay
~~~~~~~~~~~

This works the same way for the overlay suffix, which the board code uses to
pick a devicetree overlay for the adapter. It is 15 characters at most.

dev
    adapter to select, from 1 to 4, decimal

offset
    index of the GPIO descriptor, counted from 0 across the socket signals
    and then the expander's, decimal

name
    name for the signal, 12 characters at most; an empty name erases the
    descriptor

description
    description to store, 31 characters at most

overlay
    devicetree-overlay suffix to store, 15 characters at most

Example
-------

The output below is derived from the code rather than captured, since no
Gateworks board can be run here. With an in-tree devicetree there is no fsa
alias, so nothing is found and nothing is selected::

    => fsa dev
    detecting FSA Adapters:
    no FSA currently selected

The other sub-commands refuse to run until an adapter has been selected. The
usage message follows the refusal, since they report it as a usage error::

    => fsa gpio
    No FSA selected
    fsa - Flexible Socket Adapter

    Usage:
    fsa dev [dev] - show or set current FSA adapter
    ...

This is a board whose devicetree describes one adapter, with the model,
description and overlay as that adapter's EEPROMs hold them. The first two
signals come from the socket and the third from the port expander at I2C
address 0x20::

    => fsa dev 1
    selected:
    FSA1: GW16xxx
    description: my-adapter
    overlay: gw16xxx
            0 : fsa_gpio1 : PWR_EN output-high
            1 : fsa_gpio2 : CARD_DET input
            2 : gpio@20_00: LED0 output-low

One descriptor can be shown or changed on its own::

    => fsa gpio 1
    FSA1 GW16xxx showing gpio 1
    fsa_gpio2 : CARD_DET input
    => fsa gpio 1 CARD_DET output-low
    FSA1 GW16xxx updating gpio 1

An offset past the end of the adapter's descriptors is refused::

    => fsa gpio 25
    invalid index 25

Configuration
-------------

The command is built for every Gateworks Venice board, whose board code
builds board/gateworks/fsa.c unconditionally. There is no option for it.

Return value
------------

The return value $? is 0 (true) when the sub-command does its work. It is 1
(false), with the usage message shown, when the sub-command is not one of
those listed, when no adapter is selected, when the selected adapter cannot
be read, or when the offset is not a number. It is also 1, without the usage
message, when the offset is out of range, when the configuration is not one
of those listed, when the descriptor is marked NC, and when writing the user
EEPROM fails.

Note *fsa dev* reports success even when the adapter it is given is not
there, which it says as *FSA<n> not detected*.

See also
--------

* :doc:`econfig<econfig>` for the configuration bits in the board EEPROM of a
  Ventana board
* :doc:`gsc<../gsc>` for the Gateworks System Controller, which holds the
  EEPROMs of the board itself
* :doc:`gpio<../gpio>` for driving the signals these descriptors name
* :doc:`i2c<../i2c>` for reaching the adapter's EEPROMs directly
* :doc:`extension<../extension>` for applying a devicetree overlay
