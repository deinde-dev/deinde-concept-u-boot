.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pinmon (command)

pinmon command
==============

Synopsis
--------

::

    pinmon

Description
-----------

The pinmon command shows the boot mode pins of a UniPhier SoC. It takes no
arguments; the framework shows the usage message for any.

The pins are latched when the system reset is deasserted and tell the boot
ROM which device to load the first-stage image from. Being latched, they
cannot be read back from the board once it is running, which is what the
command is for: it reads the pin-monitor register the SoC keeps the latched
values in and reports the boot device the board was strapped for.

A few lines come before the listing, each shown only on the SoCs which have
the pin behind it:

STB Micon
    whether the SoC's set-top-box micro-controller is in use. It reads OFF
    where the board boots from the backend instead, which bypasses it. The
    SoCs with an internal STM report this.

Boot Swap
    whether the system bus is mapped in its swapped layout. Where it is,
    U-Boot takes the boot device to be NOR whatever the mode pins say, so
    the asterisk in the listing is not the device the board booted from.

USB Boot
    whether the SoC was strapped to boot over USB, which overrides the mode
    pins in the same way. Every SoC from Pxs2 onwards reports this; LD4,
    Pro4, Pro5 and sLD8 have no such pin.

The command can also report an SD boot, on the same footing as the USB one,
but no SoC it knows about offers that pin, so the line does not appear.

The listing which follows names every boot mode the SoC can be strapped for,
with the mode number in hex and an asterisk against the one the pins select.
What each number means differs from SoC to SoC, which is the other half of
why the command exists: the table is the one the SoC's own boot ROM uses.

The command reads the SoC ID from the revision register to find its table, so
it fails on a UniPhier SoC which U-Boot does not know about.

CONFIG_CMD_PINMON enables the command. It is ``default y``, so a UniPhier
board has it unless its defconfig turns it off.

Example
-------

This is on a UniPhier LD20 reference board strapped to boot from eMMC. The
output is derived from the code rather than captured, since no UniPhier board
can be run here::

    => pinmon
    STB Micon: ON
    Boot Swap: OFF
    USB Boot:  OFF

    Boot Mode Sel:
       00 NAND (Mirror 8, ECC  8, EraseSize 128KB, Addr 4)
       01 NAND (Mirror 8, ECC 16, EraseSize 128KB, Addr 4)
       02 NAND (Mirror 8, ECC  8, EraseSize 128KB, Addr 5)
       03 NAND (Mirror 8, ECC 16, EraseSize 128KB, Addr 5)
       04 NAND (Mirror 8, ECC  8, EraseSize 256KB, Addr 5)
       05 NAND (Mirror 8, ECC 16, EraseSize 256KB, Addr 5)
       06 NAND (Mirror 8, ECC  8, EraseSize 512KB, Addr 5)
       07 NAND (Mirror 8, ECC 16, EraseSize 512KB, Addr 5)
       08 NAND (Mirror 1, ECC  8, EraseSize 128KB, Addr 4)
       09 NAND (Mirror 1, ECC 16, EraseSize 128KB, Addr 4)
       0a NAND (Mirror 1, ECC  8, EraseSize 128KB, Addr 5)
       0b NAND (Mirror 1, ECC 16, EraseSize 128KB, Addr 5)
       0c NAND (Mirror 1, ECC  8, EraseSize 256KB, Addr 5)
       0d NAND (Mirror 1, ECC 16, EraseSize 256KB, Addr 5)
       0e NAND (Mirror 1, ECC  8, EraseSize 512KB, Addr 5)
       0f NAND (Mirror 1, ECC 16, EraseSize 512KB, Addr 5)
       10 NAND (Mirror 8, ECC  8, ONFI,            Addr 4)
       11 NAND (Mirror 8, ECC 16, ONFI,            Addr 4)
       12 NAND (Mirror 8, ECC  8, ONFI,            Addr 5)
       13 NAND (Mirror 8, ECC 16, ONFI,            Addr 5)
       14 NAND (Mirror 1, ECC  8, ONFI             Addr 4)
       15 NAND (Mirror 1, ECC 16, ONFI             Addr 4)
       16 NAND (Mirror 1, ECC  8, ONFI             Addr 5)
       17 NAND (Mirror 1, ECC 16, ONFI             Addr 5)
     * 18 eMMC (Legacy,         4bit, 1.8V, Training Off)
       19 eMMC (Legacy,         4bit, 1.8V, Training On)
       1a eMMC (Legacy,         8bit, 1.8V, Training Off)
       1b eMMC (Legacy,         8bit, 1.8V, Training On)
       1c eMMC (High Speed SDR, 8bit, 1.8V, Training Off)
       1d eMMC (High Speed SDR, 8bit, 1.8V, Training On)
       1e eMMC (Legacy,         4bit, 1.8V, Training Off)
       1f NOR  (XECS1)

Which lines appear, and which modes the listing holds, follow the SoC. An
LD4, sLD8 or LD6b reports the STB micon; a Pro4, Pro5, Pxs2 or Pxs3 does
not. Everything from Pxs2 onwards reports the USB boot pin. So a Pro4 and a
Pro5 show Boot Swap alone, and an LD4 or sLD8 shows it under the STB micon
line, with the 32 modes of their own table in place of these.

Return value
------------

The return value $? is 0 if the SoC is one the command has a table for, and 1
otherwise, in which case it reports an unsupported SoC and prints nothing
else.

See also
--------

* :doc:`mmcsetn<mmcsetn>` for the device number of the eMMC the board may
  have been strapped to boot from
* :doc:`sdsetn<sdsetn>` for the same with an SD card
* :doc:`ddrm<ddrm>` for the other UniPhier command which reports what the
  board worked out before U-Boot started, in that case the DDR PHY delays
* :doc:`bdinfo<../bdinfo>` for what U-Boot itself worked out about the board
