.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: km_checkbidhwk (command)

km_checkbidhwk command
======================

Synopsis
--------

::

    km_checkbidhwk [v]

Description
-----------

The km_checkbidhwk command checks that the board ID and hardware key in the
environment are the ones the board's inventory EEPROM reports, so that a
board does not boot software built for a different board.

The inventory EEPROM, called the IVM, is read while the board starts up and
unpacked into hush shell variables; *IVM_BoardId* and *IVM_HWKey* hold the
board ID and hardware key as hexadecimal numbers. The command compares them
against the *boardid* and *hwkey* environment variables, which are also read
as hexadecimal.

Where *boardid* or *hwkey* is missing or zero, the command first tries to
fill them in from *boardIdListHex*, the list of boards the installed
software supports. Each entry of that list is a board ID and a hardware key
in hexadecimal separated by an underscore, and the entries are separated by
anything which is not a hexadecimal digit, usually a space::

    boardIdListHex=9ce_35 9cf_36

The command walks the list and, where an entry matches the inventory, writes
that entry to *boardid* and *hwkey* and stops. A ``0x`` prefix on either
number is accepted. The walk gives up at the end of the string, and at any
entry whose board ID is zero or which has no underscore after it.

The values are only set in memory, so :doc:`saveenv<../saveenv>` is needed to
keep them.

v
    verbose: show the inventory values, the list and each entry tried. These
    lines come from the walk over *boardIdListHex*, so nothing extra is
    printed where *boardid* and *hwkey* are already set, or where the list
    is not in the environment. Any argument starting with 'v' turns this on.

Whether the values matched or not, the command then prints what it compared.
Note the board ID is shown in hexadecimal, padded to three digits, while the
hardware key is shown in decimal, although both are read and written as
hexadecimal.

Example
-------

This is the usual case, where the environment already names the board::

    => km_checkbidhwk
    boardid=0x9CE, hwkey=53

Here the environment holds neither value and the list has two entries, the
second of which matches the inventory::

    => km_checkbidhwk v
    IVM_BoardId: 2511, IVM_HWKey=54
    boardIdHwKeyList: 9ce_35 9cf_36
    trying bid=0x9CE, hwkey=53
    trying bid=0x9CF, hwkey=54
    boardid=0x9CF, hwkey=54

Where nothing matches, both sides are reported. The environment values are
zero here because no entry of the list was taken::

    => km_checkbidhwk
    Error: env boardid=0x  0, hwkey=0
           IVM bId=0x9CE, hwKey=53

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

The return value $? is 0 (true) when the two values match and 1 (false)
when they do not, which is what the PG-WCOM boards' *bootcmd* tests before
it writes the boot commands into the environment.

It is also 1 if *IVM_BoardId* or *IVM_HWKey* is missing, which happens when
the inventory could not be read at start-up.

Two error paths give something else. Where the inventory reports zero for
either value the command prints::

    Error: IVM_BoardId and/or IVM_HWKey not set!

and returns the result of the last conversion it did, which is 0 (true)
unless that conversion failed. Where *boardid* or *hwkey* is set to
something which is not a hexadecimal number it prints::

    strict_strtoul returns error: -22

and returns that -22 rather than 1.

See also
--------

* :doc:`km_setboardid` for taking the inventory values as they are, rather
  than checking them against a list
* :doc:`km_checktestboot` for the other check the boot command makes,
  whether the board should boot its test software
* :doc:`saveenv<../saveenv>` for keeping the variables this command sets
* :doc:`printenv<../printenv>` for showing them
