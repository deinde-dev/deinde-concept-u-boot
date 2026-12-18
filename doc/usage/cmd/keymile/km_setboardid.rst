.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: km_setboardid (command)

km_setboardid command
=====================

Synopsis
--------

::

    km_setboardid

Description
-----------

The km_setboardid command copies the board ID and the hardware key of a
Keymile board out of its inventory EEPROM and into the environment.

Every Keymile board carries an inventory EEPROM, called the IVM, which the
board code reads while starting up and unpacks into a set of hush shell
variables named ``IVM_*``. Two of them describe the board itself:

IVM_BoardId
    the board ID, a 16-bit number in hexadecimal, which says what kind of
    board this is

IVM_HWKey
    the hardware key, also in hexadecimal, which says which build state of
    that board it is

This command reads those two variables and writes them to the *boardid* and
*hwkey* environment variables, which the board's boot scripts use. The
values are only set in memory, so :doc:`saveenv<../saveenv>` is needed to
keep them; the command says so rather than saving them itself.

The command takes no arguments.

Example
-------

This reads the two values on a board whose IVM holds board ID 0x9ce and
hardware key 0x35::

    => km_setboardid
    set boardid=9ce
    set hwkey=35
    Execute manually saveenv for persistent storage.
    => printenv boardid hwkey
    boardid=9ce
    hwkey=35

Where the IVM could not be read at start-up — the EEPROM is missing, or one
of its blocks failed its CRC — the hush variables do not exist and the
command stops at the first one::

    => km_setboardid
    can't get the IVM_Boardid

The output above is derived from the code rather than captured, since no
Keymile board is available to run it on.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/keymile/common/common.c, which is part of every build of the km83xx
boards (kmcoge5ne, kmeter1, kmopti2, kmsupx5 and kmtepr2), of kmcent2 and
of the PG-WCOM LS102xA boards (pg_wcom_expu1 and pg_wcom_seli8, each with
an update variant).

Return value
------------

The return value $? is 0 (true) on success and 1 (false) if either
IVM_BoardId or IVM_HWKey is missing. An argument makes the command show its
usage message, which gives 1 as well.

The board's *configure* script relies on that, running the command as
``km_setboardid && ...`` so that nothing is saved when the inventory cannot
be read.

See also
--------

* :doc:`km_checkbidhwk` for checking the same two values against the list of
  boards the software supports
* :doc:`km_checktestboot` for the other check the boot command makes,
  whether the board should boot its test software
* :doc:`saveenv<../saveenv>` for keeping the variables this command sets
* :doc:`printenv<../printenv>` for showing them
