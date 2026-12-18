.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hsdk_clock (command)

hsdk_clock command
==================

Synopsis
--------

::

    hsdk_clock set [<name> <rate>]...
    hsdk_clock get
    hsdk_clock print
    hsdk_clock print_all

Description
-----------

The hsdk_clock command reads and sets the main clock rates of the ARC HS
Development Kit (HSDK) and the ARC HS4x/HS4xD Development Kit (HSDK-4xD),
the boards documented in board/synopsys/hsdk.

Three of the board's clocks can be changed:

cpu_freq
    the ARC core clock, 100 to 1000 MHz. The core PLL has a rate every 100
    MHz or so and the driver picks the nearest of them, so any rate in that
    range is accepted

axi_freq
    the system (AXI) clock, which the APB, Ethernet, USB, SDIO, GPU, DMA,
    SPI, I2C and UART clocks are divided down from. The command accepts 200
    to 800 MHz, but the hardware has only 200, 400, 600 and 800 MHz

tun_freq
    the tunnel clock, which feeds the ROM, PWM and timer clocks. The
    command accepts 0 to 150 MHz, where 0 switches the clock off, but the
    hardware has only 25, 50, 75, 100, 125 and 150 MHz

Every rate is in MHz. The command checks the ranges above itself, and the
clock driver checks that the rate is one the hardware has, reporting
``clk: invalid rate=<rate> Hz`` for one which is not and leaving the clock
as it was. The command sets the other two clocks whatever happens to one
of them, and fails once it has tried all three.

The sub-commands are:

set
    Set the three clocks. Without further arguments the rates are taken
    from the environment variables named above, and a variable which is
    not set leaves that clock alone. With arguments they are given as
    pairs of a name and a rate, in any order, and only the clocks named
    are changed.

get
    Read the three clocks and save their rates in those same environment
    variables, so that they can be looked at, edited and given back to
    *set*. The variables are only set in memory, so
    :doc:`saveenv<../saveenv>` is needed to keep them.

print
    Show the core, tunnel, system and DDR clocks.

print_all
    Show every clock the board uses, grouped by clock domain: the core
    domain, the system domain with each of its divided clocks, DDR, HDMI
    on the HSDK-4xD, and the tunnel domain. The DDR and HDMI clocks and
    the GPU DMA and configuration clocks are shown only on the board which
    has them.

Neither *print* sub-command changes anything, and the DDR clock appears in
both of them only to be read: this command never sets it.

Example
-------

This sets the three clocks and shows the result::

    hsdk# hsdk_clock set cpu_freq 1000 axi_freq 800 tun_freq 25
    Set clocks to values specified in args
    hsdk# hsdk_clock print
    HSDK: clock 'cpu-clk' rate 1000 MHz
    HSDK: clock 'tun-clk' rate 25 MHz
    HSDK: clock 'axi-clk' rate 800 MHz
    HSDK: clock 'ddr-clk' rate 800 MHz

This saves the same rates in the environment and sets them again from
there::

    hsdk# hsdk_clock get
    Clock values are saved to environment
    hsdk# printenv cpu_freq axi_freq tun_freq
    cpu_freq=1000
    axi_freq=800
    tun_freq=25
    hsdk# hsdk_clock set
    Set clocks to values specified in environment

A rate outside the range of its clock is refused, and nothing is set::

    hsdk# hsdk_clock set cpu_freq 2000
    Set clocks to values specified in args
    Variable 'cpu_freq' must be between 100 and 1000

A rate within the range but not one the hardware has passes the command's
own check and is refused by the clock driver::

    hsdk# hsdk_clock set axi_freq 300
    Set clocks to values specified in args
    clk: invalid rate=300000000 Hz

So is a name the command does not know, or a name with no rate after it::

    hsdk# hsdk_clock set ddr_freq 800
    Set clocks to values specified in args
    Unexpected argument 'ddr_freq', can't parse
    hsdk# hsdk_clock set cpu_freq
    Set clocks to values specified in args
    unexpected argument number: 1

The output above is derived from the code rather than captured, since no
HSDK board is available to run it on. The rates differ from one board and
configuration to the next; those shown are the ones just set, except for
the DDR clock, which is whatever the boot ROM left it at.

Configuration
-------------

The command has no CONFIG of its own. It is built with the rest of
board/synopsys/hsdk/hsdk.c, which is part of every build of
hsdk_defconfig and hsdk_4xd_defconfig, the only boards using it. Reading
and setting the clocks needs CONFIG_CLK_HSDK, which both of them enable.

Return value
------------

The return value $? is 0 (true) on success. It is 1 (false) when:

* the sub-command is missing or is not one of the four above;
* *set* is given an odd number of arguments, a name it does not know, a
  rate it cannot parse or a rate outside the range of its clock;
* *set* asks for a rate which the clock driver refuses, or cannot switch
  the tunnel clock off;
* *get* cannot read one of the three clocks or cannot set one of the
  variables.

The two *print* sub-commands report a clock they cannot read, but still
succeed.

See also
--------

* :doc:`hsdk_init<hsdk_init>` for the cluster configuration, which is
  applied separately from the clock rates
* :doc:`hsdk_go<hsdk_go>` for starting an application once both are set
* :doc:`clk<../clk>` for the generic clock command, which the HSDK does
  not enable
* :doc:`saveenv<../saveenv>` for keeping the rates *get* writes
