.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cpld_reset (command)

cpld_reset command
==================

Synopsis
--------

::

    cpld_reset
    cpld_reset conf
    cpld_reset init

Description
-----------

The cpld_reset command resets the NXP LS1021A-TWR through the CPLD which
sequences the board, rather than through the SoC's own reset. That matters
because the CPLD is what hands the SoC its Reset Configuration Word and
points it at a flash bank and a SerDes lane assignment, so a CPLD reset is
the way to make a change to those take effect, and the way to undo one.

conf
    reset the board with the CPLD's configuration registers as they stand.
    Anything :doc:`boot_bank` or :doc:`lane_bank` has written is therefore
    kept, which is what makes those commands take effect. This is the
    default when no argument is given

init
    reset the board and put the CPLD's own registers back to their power-on
    values first, so the physical switches are in charge again and the
    overrides written by the other two commands are gone

Either form writes a single register of the CPLD and the board goes down
immediately, so the command prints nothing and does not return.

Example
-------

Resetting with the current configuration. The command prints nothing of its
own, so the next thing on the console is the firmware starting up again::

    => cpld_reset

An argument which is neither conf nor init draws the usage message::

    => cpld_reset default
    cpld_reset - Reset via CPLD

    Usage:
    cpld_reset conf
            -reset with current CPLD configuration
    init
            -reset and initial CPLD configuration with default value

Configuration
-------------

The command is part of the board code rather than of a command Kconfig
symbol of its own. It is present unless the build boots from QSPI
(CONFIG_QSPI_BOOT or CONFIG_SD_BOOT_QSPI).

Return value
------------

The command does not return on success, since the board resets. For an
argument it does not recognise the return value $? is set to 1 (false) and
the usage message is shown.

See also
--------

* :doc:`boot_bank` for choosing which flash bank the CPLD points the SoC at,
  which needs one of these resets to take effect
* :doc:`lane_bank` for the SerDes lane assignment the same CPLD multiplexes,
  which needs one too
* :doc:`reset<../reset>` for resetting the SoC alone, leaving the CPLD and so
  the board's configuration as they are
