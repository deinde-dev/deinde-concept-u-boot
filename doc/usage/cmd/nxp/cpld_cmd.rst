.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cpld_cmd (command)

cpld_cmd command
================

Synopsis
--------

::

    cpld_cmd reset
    cpld_cmd reset altbank
    cpld_cmd lane_mux <lane> <mux_value>
    cpld_cmd dump

Description
-----------

The cpld_cmd command drives the CPLD of the NXP P2041RDB, which sequences the
board's reset and selects the flash bank the SoC boots from, and also
multiplexes four of the SerDes lanes between the expansion slots and the
on-board devices.

reset
    select the default flash bank and reset the board, honouring the CPLD's
    power-on configuration registers. A bank name which is not altbank is
    ignored, so it has the same effect

reset altbank
    select the alternate flash bank, which holds the second copy of the
    firmware, and reset the board

lane_mux <lane> <mux_value>
    route one SerDes lane, both arguments being hexadecimal. The lane is 6, a,
    c or d and the value selects between the expansion slot and the on-board
    device:

    .. list-table::
       :header-rows: 1

       * - Lane
         - Value 0
         - Value 1 (default)
       * - 6
         - slot 1
         - SGMII
       * - a
         - slot 2
         - Aurora
       * - c
         - slot 2
         - SATA 0
       * - d
         - slot 2
         - SATA 1

    Any other lane is reported as *Invalid value* and the multiplexing
    register is left as it is. The board keeps running either way, since the
    lanes are read by the SerDes block at reset

dump
    show the CPLD registers by name, each as a hexadecimal byte: the CPLD
    version, the board version, the reset and software control registers, the
    power-on configuration, the JTAG and clock selections, the flash bank
    selection, the SerDes multiplexing and the second DIP switch. The code is
    compiled only when the board file is built with DEBUG defined

Example
-------

This resets the board into the alternate bank. The command produces no output
of its own, so the next thing on the console is the firmware in that bank
starting up::

    => cpld_cmd reset altbank

This routes lane 6 to the first expansion slot, which the SerDes block picks
up at the next reset::

    => cpld_cmd lane_mux 6 0

A lane the CPLD does not multiplex is reported::

    => cpld_cmd lane_mux 7 0
    Invalid value

An unrecognised sub-command leaves the board running and shows the usage
message::

    => cpld_cmd foo
    cpld_cmd - Reset the board or pin multiplexing selection using the CPLD sequencer

    Usage:
    cpld_cmd reset - hard reset to default bank
    cpld_cmd reset altbank - reset to alternate bank
    cpld_cmd lane_mux <lane> <mux_value> - set multiplexed lane pin
            lane 6: 0 -> slot1
                    1 -> SGMII (Default)
            lane a: 0 -> slot2
                    1 -> AURORA (Default)
            lane c: 0 -> slot2
                    1 -> SATA0 (Default)
            lane d: 0 -> slot2
                    1 -> SATA1 (Default)

Configuration
-------------

The command has no CONFIG of its own. It is built from the board's own
directory, so it is present on every P2041RDB build.

Return value
------------

A sub-command which resets the board does not return, so there is no return
value to check. Where the usage message is shown instead — the command on its
own, an unrecognised sub-command, or lane_mux without a lane and a value —
the return value $? is set to 1 (false). It is set to 0 (true) for a
lane_mux which is carried out and for dump.

See also
--------

* :doc:`cpld<../cpld>` for the same command on the other QorIQ and Layerscape
  boards, which have no SerDes multiplexing to offer
* :doc:`boot_bank` for selecting the flash bank on the LS1021A-TWR and the
  LS1012A-RDB, whose reset and lane multiplexing are separate commands
* :doc:`lane_bank` for the LS1021A-TWR's SerDes multiplexing, which is a
  command of its own rather than a sub-command
* :doc:`lx2160_serdes` for reading the SerDes configuration of an LX2160A,
  which has no multiplexer to drive
* :doc:`reset<../reset>` for resetting the SoC without choosing a flash bank
* :doc:`bmode<../imx/bmode>` for choosing where the boot ROM of an i.MX part
  looks for its image, and resetting into that choice
