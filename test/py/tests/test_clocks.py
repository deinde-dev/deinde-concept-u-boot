# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the clocks and clock commands

Each command is defined by the machine code of its SoC, so neither sandbox nor
any QEMU board which CI runs has one: the tests run on the i.MX93 and RK3288
boards in the lab. Both commands only read clock registers, so nothing they do
survives a reset.
"""

import re
import pytest

# Names the i.MX9 form prints, in the order do_showclocks() prints them
IMX9_CLOCKS = [
    'ARM_PLL', 'DRAM_PLL',
    'SYS_PLL_PFD0', 'SYS_PLL_PFD0_DIV2',
    'SYS_PLL_PFD1', 'SYS_PLL_PFD1_DIV2',
    'SYS_PLL_PFD2', 'SYS_PLL_PFD2_DIV2',
    'ARM CORE', 'IPG', 'UART3', 'USDHC1', 'FLEXSPI',
]

# Names the RK3288 form prints, in the order do_clock() prints them
RK3288_CLOCKS = ['osc', 'apll', 'dpll', 'cpll', 'gpll', 'npll']

def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    A real console puts a blank line between the lines of output, so drop
    those.

    Args:
        ubman: U-Boot console
        cmd: Command to run

    Returns:
        list of str: the lines the command printed
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]

@pytest.mark.buildconfigspec('arch_imx9')
def test_clocks_cmd(ubman):
    """Check the listing the clocks command prints on an i.MX9

    The rates differ from board to board and from part to part, so check the
    form of the listing: one line per clock, in the order the command prints
    them, with the rates in a column.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'clocks')
    assert ubman.run_command('echo $?') == '0'
    assert len(lines) == len(IMX9_CLOCKS)

    rates = {}
    for name, line in zip(IMX9_CLOCKS, lines):
        mat = re.match(r'^(\S+(?: \S+)*) +(\d+) MHz$', line)
        assert mat, f'malformed line {line!r}'
        assert mat.group(1) == name
        rates[name] = int(mat.group(2))

    # Every rate sits in the same column
    assert len(set(line.index(' MHz') for line in lines)) == 1

    # The Arm PLL and the core it feeds are running, or U-Boot would not be
    assert rates['ARM_PLL']
    assert rates['ARM CORE']

@pytest.mark.buildconfigspec('rockchip_rk3288')
def test_clock_cmd(ubman):
    """Check the listing the clock command prints on an RK3288

    The PLL rates depend on the board's memory and on what the boot ROM left
    behind, so check the form of the listing and the two rates which the
    design fixes.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'clock')
    assert ubman.run_command('echo $?') == '0'
    assert len(lines) == len(RK3288_CLOCKS)

    rates = {}
    for name, line in zip(RK3288_CLOCKS, lines):
        mat = re.match(r'^(\w+): (\d+)$', line)
        assert mat, f'malformed line {line!r}'
        assert mat.group(1) == name
        rates[name] = int(mat.group(2))

    # The crystal every other clock comes from is 24 MHz by design
    assert rates['osc'] == 24000000

    # The Arm and general PLLs are running, or U-Boot would not be
    assert rates['apll']
    assert rates['gpll']
