.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: getclk (command)

getclk command
==============

Synopsis
--------

::

    getclk <clk index>

Description
-----------

The getclk command reports the rate of one clock of a TI Keystone 2 SoC. The
rate is worked out from the registers each time the command runs -- the PLL
multiplier, pre-divider and output divider for a PLL, and the PLLDIVn
dividers for a system clock derived from the main PLL -- so it shows what the
hardware is doing rather than what the board's table asked for.

The clock is named by an index rather than by name. The indexes come from
CLK_LIST in asm/arch/clock.h, which the long help prints in full:

=====  ==================  =============================================
Index  Clock               Note
=====  ==================  =============================================
0      core_pll_clk        the main PLL, which the ARM cores run from
1      pass_pll_clk        the packet accelerator PLL
2      tetris_pll_clk      the ARM PLL; not fitted on K2E
3      ddr3a_pll_clk       the DDR3 PLL, DDR3A on K2HK
4      ddr3b_pll_clk       K2HK only
5-13   sys_clk0_*          the main PLL through PLLDIV1, then /2 to /24
14-18  sys_clk1_*          the main PLL through PLLDIV2, then /3 to /12
19     sys_clk2_clk        the main PLL through PLLDIV3
20     sys_clk3_clk        the main PLL through PLLDIV4
21     uart_pll_clk        K2G only
=====  ==================  =============================================

A clock the SoC does not have reports 'Not available' rather than an error,
and so does an index which is not in the list at all: the rate comes back as
zero in both cases and the command does not tell the two apart. The index is
read with dectoul(), which gives 0 for anything that is not a decimal number,
so a mistyped index reports the main PLL rather than complaining.

Example
-------

The main and packet-accelerator PLLs of a k2hk_evm whose efuses report the
1.2GHz speed grade. The output is derived from the code and the board's own
PLL table rather than captured, since no Keystone 2 board is available
here::

    => getclk 0
    clock index [0] - frequency 1200000000
    => getclk 1
    clock index [1] - frequency 983040000

The UART PLL, which only K2G has::

    => getclk 21
    clock index [21] Not available

Configuration
-------------

The command is built for every Keystone 2 board and has no Kconfig symbol of
its own: arch/arm/mach-keystone/Makefile adds cmd_clock.o to every build
which is not an xPL one.

Return value
------------

The return value $? is set to 0 (true) whether the clock has a rate or is
reported as not available. It is set to 1 (false) only when the command is
given other than one argument, in which case it shows its usage message with
the list of indexes.

See also
--------

* :doc:`pllset<pllset>` for changing the rate this command reports
* :doc:`psc<psc>` for powering up the modules these clocks feed
