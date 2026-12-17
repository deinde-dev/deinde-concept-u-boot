.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pllset (command)

pllset command
==============

Synopsis
--------

::

    pllset <pll> <mult> <div> <OD>

Description
-----------

The pllset command reprograms one of the phase-locked loops of a TI
Keystone 2 SoC, so that a clock the board sets up at boot can be moved while
U-Boot is running. It is a bring-up aid: the board's own table in
board/ti/ks2_evm/board_k2*.c is what sets the PLLs when U-Boot starts, and
this command writes the same three numbers to one of them by hand.

Which PLLs can be named depends on the SoC, since each has a different set:

=======  =============================  ======================
SoC      Accepted names                 Boards
=======  =============================  ======================
K2HK     pa, arm, ddr3a, ddr3b          k2hk_evm, k2hk_hs_evm
K2E      pa, ddr3                       k2e_evm, k2e_hs_evm
K2L      pa, arm, ddr3                  k2l_evm, k2l_hs_evm
K2G      pa, arm, ddr3                  k2g_evm, k2g_hs_evm
=======  =============================  ======================

Only the leading characters of the name are compared, so 'pa' matches
'packet' as well, and on K2E, K2L and K2G 'ddr3a' names the one DDR3 PLL
those parts have. K2HK is the other way about: it compares all five
characters of 'ddr3a' and 'ddr3b', so a bare 'ddr3' names neither. An
unrecognised name shows the usage message.

The main (core) PLL cannot be named, so the clock the ARM cores and most of
the chip run from is out of reach of this command; it is set once, from the
speed the efuses report, before the command line starts.

The three numbers are decimal and are the multiplier, the pre-divider and the
output divider as the data sheet counts them, each one more than the value
written to the register:

.. code-block:: none

    output = input / div * mult / OD

For the PA PLL of a K2HK, whose input is the 122.88MHz pa_clk, 16, 1 and 2
therefore give the 983.04MHz the board boots with.

Nothing checks the numbers against what the PLL can lock to, and nothing
reports a PLL which fails to lock: init_pll() programs the registers, waits
out the reset and lock delays and returns. A combination the hardware cannot
reach leaves the clock wherever the PLL ends up, which on a PLL feeding the
running code means a hang rather than an error message.

Example
-------

Setting the PA PLL of a k2hk_evm to the multiplier, divider and output
divider the board uses itself. The number in the message is the internal PLL
identifier -- 1 for arm, 2 for pa, 3 for ddr3a and 4 for ddr3b -- rather than
anything the user typed. The output is derived from the code, since no
Keystone 2 board is available here::

    => pllset pa 16 1 2
    Trying to set pll 2; mult 16; div 1; OD 2

A name the SoC does not have, with the usage message naming the ones it
does::

    => pllset foo 16 1 2
    pllset - set pll multiplier and pre divider

    Usage:
    pllset <pa|arm|ddr3a|ddr3b> <mult> <div> <OD>

Configuration
-------------

The command is built for every Keystone 2 board and has no Kconfig symbol of
its own: arch/arm/mach-keystone/Makefile adds cmd_clock.o to every build
which is not an xPL one. The names it accepts come from PLLSET_CMD_LIST,
which each SoC's asm/arch/clock-k2*.h defines.

Return value
------------

The return value $? is set to 0 (true) once the PLL has been programmed,
whether or not it locks or the result is sensible. It is set to 1 (false)
when the command is given other than four arguments, or a PLL name the SoC
does not have, in which case it shows its usage message and writes nothing.

See also
--------

* :doc:`getclk<getclk>` for reading back the rate a PLL and its dividers end
  up at
* :doc:`psc<psc>` for powering up the modules those clocks feed
