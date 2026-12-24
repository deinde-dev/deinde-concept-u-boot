.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: clocks (command)

clocks command
==============

Synopsis
--------

::

    clocks

Description
-----------

The clocks command reports the rates of the clocks an SoC's own low-level code
knows about. It is not one command but a dozen: each SoC family defines its own
*clocks* in its architecture code, so the clocks reported, their names, their
units and the layout of the listing all depend on which SoC the board has.
There is no sub-command and no option.

The rates are read from the clock-control registers each time the command runs,
so the listing shows what the hardware is doing now rather than what U-Boot
asked for while starting up. A clock which neither the boot ROM nor U-Boot has
enabled reads as 0, since the helpers behind the command report 0 for a PLL
whose output is switched off and for a clock root which is gated.

These are the forms the command takes:

i.MX 5, 6, 7 and 7ULP
    the PLL rates in MHz, a blank line, then the bus, peripheral and controller
    clocks in kHz. i.MX7ULP ends with the system clock generator report which
    scg_a7_info() prints. The clocks listed differ between the families, and
    some lines depend on the configuration: the CSPI line is only printed where
    CONFIG_MXC_SPI=y, and i.MX53 adds PLL4.

i.MX8M
    the Arm and DRAM PLLs, each output of the two system PLLs, and the UART1,
    USDHC1 and QSPI clock roots, all in MHz. The system PLL outputs are fixed
    by the design, so each is named after the rate it carries.

i.MX8ULP
    the three SDHC controller clocks, then the oscillator, the fast internal
    oscillator, the PLLs with their fractional dividers, and the LPAV, NIC and
    crossbar clocks, all in MHz.

i.MX9
    the Arm and DRAM PLLs and the system PLL dividers, then the Arm core, IPG,
    UART3, USDHC1 and FlexSPI clocks, all in MHz. This is the one form which
    prints the names and the rates each in a column.

i.MX28 and i.MX23
    the CPU, bus, EMI and GPMI clocks in MHz.

Vybrid VF610
    a blank line, then the CPU, bus and IPG clocks in MHz.

SoCFPGA
    whatever cm_print_clock_quick_summary() prints for the device family built
    — Cyclone V and Arria V, Arria 10, Stratix 10, Agilex, Agilex 5 or N5X —
    which is the MPU and DDR clocks, the oscillators and the controller clocks,
    in kHz.

Atheros AR934x
    the CPU, memory and AHB clocks in MHz, after re-reading the PLL registers
    into the global data.

MPC83xx
    a 'Clock configuration:' heading followed by an indented line per clock in
    MHz. Where CONFIG_CLK_MPC83XX=y the clock driver provides the command
    instead, and it prints one ``<name> = <rate> MHz`` line for each clock the
    driver finds valid on that SoC, so a clock which the part does not have is
    left out rather than reported as 0.

Most forms are declared with CONFIG_SYS_MAXARGS, so an extra argument is
accepted and ignored. The two MPC83xx forms accept no argument and show the
usage message instead. Every form but the one in arch/powerpc/cpu/mpc83xx is
repeatable, so pressing Enter after it runs it again.

The i.MX9 form is declared as a command which takes no options, so where
CONFIG_CMD_ARG_CHECK is enabled an option such as 'clocks -x' shows the usage
message rather than being ignored. The other forms still accept one.

Example
-------

This is an i.MX8M Quad EVK. The output is worked out from the code rather than
captured, since the board cannot be run here: SYS_PLL1 and SYS_PLL2 are fixed
at 800 MHz and 1 GHz by the design and each output is named after its own rate,
clock_init() sets the Arm PLL to 1 GHz on a consumer-grade part, and the DRAM
PLL is at 800 MHz for the LPDDR4 of this board, which runs at 3200 MT/s. The
board has no QSPI and U-Boot does not program the third system PLL, so both
read as 0::

    => clocks
    ARM_PLL        1000 MHz
    DRAM_PLL         800 MHz
    SYS_PLL1_800         800 MHz
    SYS_PLL1_400         400 MHz
    SYS_PLL1_266         266 MHz
    SYS_PLL1_200         200 MHz
    SYS_PLL1_160         160 MHz
    SYS_PLL1_133         133 MHz
    SYS_PLL1_100         100 MHz
    SYS_PLL1_80          80 MHz
    SYS_PLL1_40          40 MHz
    SYS_PLL2_1000        1000 MHz
    SYS_PLL2_500         500 MHz
    SYS_PLL2_333         333 MHz
    SYS_PLL2_250         250 MHz
    SYS_PLL2_200         200 MHz
    SYS_PLL2_166         166 MHz
    SYS_PLL2_125         125 MHz
    SYS_PLL2_100         100 MHz
    SYS_PLL2_50          50 MHz
    SYS_PLL3              0 MHz
    UART1                25 MHz
    USDHC1              400 MHz
    QSPI                  0 MHz

An industrial-grade part of the same SoC reports 800 MHz for the Arm PLL, and
a board with a different memory reports the DRAM PLL rate its data rate needs.
The columns of this form are not aligned with each other: each line carries its
own padding, so a longer name pushes its rate further to the right. The i.MX9
form is the one which prints both in a column.

This is the i.MX9 form, captured from an i.MX93 FRDM board in the lab, where
test/py/tests/test_clocks.py runs the command. The rates are this board's own:
another i.MX93 design, or the same board after a different boot path has
programmed the PLLs, reports its own::

    => clocks
    ARM_PLL                1692 MHz
    DRAM_PLL                933 MHz
    SYS_PLL_PFD0           1000 MHz
    SYS_PLL_PFD0_DIV2       500 MHz
    SYS_PLL_PFD1            800 MHz
    SYS_PLL_PFD1_DIV2       400 MHz
    SYS_PLL_PFD2            625 MHz
    SYS_PLL_PFD2_DIV2       312 MHz
    ARM CORE               1692 MHz
    IPG                     133 MHz
    UART3                    24 MHz
    USDHC1                  200 MHz
    FLEXSPI                 200 MHz

The system PLL dividers are fixed by the design, so SYS_PLL_PFD0 and its
halved output are the same on every i.MX93. The rate shown for a divider is
truncated to whole MHz, which is why SYS_PLL_PFD2_DIV2 reads as 312 rather
than as half of 625.

Configuration
-------------

The command has no CONFIG symbol of its own. Each form is built with the clock
code of its SoC, so a board has the command if it has that SoC; the MPC83xx
form depends on CONFIG_CLK_MPC83XX, which chooses between the two. The i.MX and
SoCFPGA forms are left out of an xPL build.

Return value
------------

The return value $? is 0 (true), whatever the clocks are doing: the command
reports rates rather than judging them, and a rate it cannot read is reported
as 0 rather than as a failure.

The MPC83xx clock driver's form is the exception. It asks the clock uclass for
a device first and returns that error if there is none, which sets $? to 1
(false) with nothing printed.

See also
--------

* :doc:`clk<clk>` for the clocks the driver model knows about, which is a
  different set: this command reads the SoC's registers directly and needs no
  clock driver
* :doc:`clock<rockchip/clock>` for the same job on an RK3288, which asks the
  clock driver for the rate of each PLL
* :doc:`bdinfo<bdinfo>` for the board's clock rates as the global data records
  them, which is where the AR934x form of this command puts what it reads
* :doc:`cpu<cpu>` for the CPU's own view of its frequency
