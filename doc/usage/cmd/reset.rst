.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: reset (command)

reset command
=============

Synopsis
--------

::

    reset
    reset -h
    reset -u
    reset -w

Description
-----------

Perform reset of the CPU. By default does COLD reset, which resets CPU,
DDR and peripherals, on some boards also resets external PMIC.

-w
    Do WARM reset: reset CPU but keep peripheral/DDR/PMIC active.

-h
    Do a hot reset, if supported, which returns back to the program which
    started U-Boot.

-u
    Reset to firmware UI (EFI app only). Sets the
    EFI_OS_INDICATIONS_BOOT_TO_FW_UI bit in the OsIndications variable and
    performs a warm reset, causing the firmware to boot directly to its
    setup/configuration interface.

Where no device supports the level asked for, each more drastic level is
tried in turn, in the order warm, cold, power, power off, hot and firmware
UI. If none of them works the command reports that a system reset is not
supported and stops the board.

Example
-------

Reset the board. U-Boot starts again from the beginning, so its banner and
the rest of the start-up output follow, here on sandbox::

    => reset
    resetting ...


    Deinde Concept U-Boot 2026.12-rc3-g4d2f9c89e55d (Dec 01 2026 - 07:16:53 -0700)

    Reset Status: WARM Reset Status: COLD
    Model: sandbox
    DRAM:  256 MiB

An unknown level leaves the board running and shows the usage message::

    => reset -x
    reset - Perform RESET of the CPU

    Usage:
    reset - cold boot without level specifier
    reset -h - hotreset if implemented
    reset -u - reset to firmware UI if implemented
    reset -w - warm reset if implemented

Configuration
-------------

The level specifiers are read by the sysreset implementation of the command,
which CONFIG_SYSRESET_CMD_RESET provides. Where an architecture provides
do_reset() of its own the specifier is ignored and the board does the only
reset that code knows how to do.

With CONFIG_CMD_ARG_CHECK enabled an argument which is not a level
specifier shows the usage message, so a missing dash does not turn into a
cold reset. Without it such an argument is ignored, as it always has been.

Return value
------------

The command does not return when the reset happens, so there is no return
value to check. An unknown level, or more than one argument, shows the usage
message instead of resetting, in which case the return value $? is set to 1
(false).

See also
--------

* :doc:`poweroff<poweroff>` for switching the board off rather than
  restarting it
* :doc:`bootcount<bootcount>` for the counter which each reset steps on
* :doc:`panic<panic>` for stopping the board after reporting a problem
* :doc:`wdt<wdt>` for a watchdog timer, which resets the board when it is
  left unserviced
* :doc:`crosec<crosec>` for restarting the embedded controller of a Chromebook
  rather than the board
* :doc:`sbi<riscv/sbi>` for whether the RISC-V firmware below U-Boot offers
  the system reset extension this command uses
* :doc:`bmode<imx/bmode>` for choosing where the boot ROM of an i.MX part looks
  for its image, and resetting into that choice
* :doc:`cpld<cpld>` for resetting an NXP QorIQ board into another flash bank
  through the CPLD which sequences its reset
* :doc:`esbc_halt<nxp/esbc_halt>` for spinning the core of an NXP QorIQ or
  Layerscape board, which only a reset undoes
* :doc:`qixis_reset<nxp/qixis_reset>` for resetting an NXP development board
  into a chosen boot source
