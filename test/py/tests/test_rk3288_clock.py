# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the RK3288 clock command

The command lists the rate of the oscillator and of each phase-locked loop of
an RK3288 SoC. The machine code of that SoC defines it, so neither sandbox nor
any QEMU board which CI runs has it: the tests run on the lab's Rock 2 and
Chromebook Jerry. The command only reads, so nothing it does survives a reset.
"""

import re
import pytest

# Clocks the command asks the driver for, in the order it lists them
CLOCKS = ['osc', 'apll', 'dpll', 'cpll', 'gpll', 'npll']

# Rate of the crystal which every other clock is derived from, in Hz
OSC_HZ = 24000000

# Rate a PLL in deep-slow mode reports, in Hz
DEEP_SLOW_HZ = 32768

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
    return [line.strip() for line in ubman.run_command(cmd).splitlines()
            if line.strip()]

@pytest.mark.buildconfigspec('rockchip_rk3288')
def test_rk3288_clock(ubman):
    """Check the listing the clock command prints

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'clock')
    assert ubman.run_command('echo $?') == '0'

    rates = {}
    for line in lines:
        mat = re.match(r'^([a-z]+): ([0-9]+)$', line)
        assert mat, f'malformed line {line!r}'
        rates[mat.group(1)] = int(mat.group(2))

    # A clock the driver refuses to hand out is left out of the listing, so
    # every name must be there, in the order the command asks for them
    assert list(rates) == CLOCKS

    # The rates are the board's own, but the oscillator is a fixed crystal and
    # a PLL reports either a whole number of MHz, the oscillator rate while it
    # is in slow mode, or 32768 Hz in deep-slow mode
    assert rates['osc'] == OSC_HZ
    for name in CLOCKS[1:]:
        assert rates[name] == DEEP_SLOW_HZ or \
            (rates[name] and not rates[name] % 1000000), \
            f'{name} reports {rates[name]} Hz'

    # The entry takes one argument, which the command ignores
    assert get_lines(ubman, 'clock extra') == lines

    # A second argument is more than the entry accepts
    assert get_lines(ubman, 'clock extra extra')[0] == \
        'clock - display information about clocks'
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('rockchip_rk3288')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_rk3288_clock_option(ubman):
    """Check that the clock command refuses an option

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, 'clock -x')[0] == \
        'clock - display information about clocks'
    assert ubman.run_command('echo $?') == '1'
