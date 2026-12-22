.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: boottype (command)

boottype command
================

Synopsis
--------

::

    boottype [print]

Description
-----------

The boottype command asks the i.MX8 system controller which container the
part booted from and records the answer in the environment variable
``boottype``. The boot ROM chooses between the containers written to the boot
device, falling back from one to the next when a container does not
authenticate, so this is the way to find out which image is actually running
and whether the primary one was rejected.

The value is written as a decimal number:

0
    SC_MISC_BT_PRIMARY, the primary container

1
    SC_MISC_BT_SECONDARY, the secondary container, used when the primary one
    could not be started

2
    SC_MISC_BT_RECOVERY, the recovery container

3
    SC_MISC_BT_MANUFACTURE, the manufacturing container

4
    SC_MISC_BT_SERIAL, serial download, where the image came over USB rather
    than from the boot device

print
    also print the value, as ``Boottype: <n>``. The variable is set either
    way. Any second argument does this, not the word *print* alone, since the
    command looks at how many arguments it was given rather than at what they
    say.

The command takes no option, so ``boottype -x`` shows the usage message where
CONFIG_CMD_ARG_CHECK is enabled, and prints the value without it, as any other
second word does. More than one argument shows the usage message as well, and
again only where that option is enabled.

Nothing else is reported: the names above are not printed, so a script which
wants to act on the boot type compares the variable against these numbers.

Example
-------

This is a Colibri iMX8X, captured from the colibrimx8 board in the lab, where
test/py/tests/test_imx8.py runs the command. The board is loaded over USB for
each test run, so the system controller reports serial download::

    => boottype
    => echo $boottype
    4

The same with the value printed as well::

    => boottype print
    Boottype: 4

The usage message lists the values, which is the only place the names appear::

    => boottype print again
    boottype - save current boot-container in env variable 'boottype'
    Usage:
    boottype possible values for boottype:
    0: SC_MISC_BT_PRIMARY
    1: SC_MISC_BT_SECONDARY
    2: SC_MISC_BT_RECOVERY
    3: SC_MISC_BT_MANUFACTURE
    4: SC_MISC_BT_SERIAL
    [print] - print current boottype

A board which fell back to the secondary container reports 1, which a boot
script can use to warn that the primary image needs rewriting. This one is
derived from the code, since a board in the lab boots the image it is given::

    => boottype
    => if test $boottype = 1; then echo running the backup image; fi
    running the backup image

Configuration
-------------

The command is available on every i.MX8 board: arch/arm/mach-imx/imx8/misc.c
is built unconditionally for CONFIG_ARCH_IMX8, so there is no CONFIG symbol
of its own. It needs the system controller, which answers through the
firmware below U-Boot.

Return value
------------

The return value $? is 0 (true) when the boot type has been read, and 1
(false) when the system controller does not answer, which is reported as
``boottype cannot be retrieved``. Where CONFIG_CMD_ERR_MSG is disabled that
message is left out and the command reports ``boottype: failed`` in its
place. Giving more than one argument shows the usage message, which also
gives 1.

See also
--------

* :doc:`printenv<../printenv>` for reading the variable the command sets
* :doc:`fuse<../fuse>` for the fuses which decide where the boot ROM looks for
  a container in the first place
* :doc:`bmode<bmode>` for choosing the device the next boot comes from, on the
  i.MX parts which have it
* :doc:`snvs_cfg<snvs_cfg>` for the other i.MX8 commands which ask the system
  controller to act, in their case on the tamper detectors
