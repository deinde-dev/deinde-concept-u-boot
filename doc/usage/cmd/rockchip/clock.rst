.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: clock (command)

clock command
=============

Synopsis
--------

::

    clock

Description
-----------

The clock command reports the rate of the oscillator and of each phase-locked
loop of an RK3288 SoC. It is defined by the machine code of that SoC alone, so
no other board has it, and it takes no sub-command and no option. Where
CONFIG_CMD_ARG_CHECK is enabled an option such as 'clock -x' shows the usage
message; an extra argument is accepted and ignored either way.

The command asks the Rockchip clock driver for the rate of each clock of the
clock and reset unit in turn:

osc
    the 24 MHz crystal every other clock is derived from

apll
    the Arm PLL, which feeds the Cortex-A17 cores

dpll
    the DDR PLL, which the memory controller sets to the rate its timings ask
    for

cpll
    the codec PLL

gpll
    the general PLL, which feeds the bus, the peripherals and most controllers

npll
    the new PLL, which U-Boot does not program: it reads whatever the boot ROM
    left it at, which is the oscillator rate while the PLL is in slow mode

The rate is printed in Hz, as a decimal number, with no padding. A clock the
driver refuses to hand out is left out of the listing rather than reported as
an error, so a listing short of a line means that clock could not be requested.

Example
-------

This is a Firefly-RK3288. The output is worked out from the code rather than
captured, since the board cannot be run here: U-Boot sets the Arm PLL to
1800 MHz and the general and codec PLLs to 594 MHz and 384 MHz, and the memory
controller sets the DDR PLL to the 666 MHz this board's devicetree asks for::

    => clock
    osc: 24000000
    apll: 1800000000
    dpll: 666000000
    cpll: 384000000
    gpll: 594000000
    npll: 24000000

Another board reports a different DDR PLL rate, since that one comes from the
board's own memory timings, and a board whose boot ROM starts the new PLL
reports that rate for npll.

Configuration
-------------

The command has no CONFIG symbol of its own. It is built with the RK3288
machine code, so every RK3288 board has it and no other board does.

Return value
------------

The return value $? is 0 (true) whatever the clocks are doing, and 1 (false)
where the clock driver cannot be found at all: the command prints
'clk-uclass not found' in that case and lists nothing. Where
CONFIG_CMD_ERR_MSG is disabled that message is left out and the command
framework reports the command's name and the error number in its place.

See also
--------

* :doc:`clocks<../clocks>` for the same job on an i.MX, SoCFPGA, Atheros or
  MPC83xx SoC, which reads the clock registers itself rather than asking a
  driver
* :doc:`clk<../clk>` for the whole driver-model clock tree, which lists these
  PLLs along with everything derived from them
* :doc:`bdinfo<../bdinfo>` for the clock rates the global data records
