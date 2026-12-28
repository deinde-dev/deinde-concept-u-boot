# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the bootaux, prepaux and stopaux commands

These drive the auxiliary Cortex-M core of an i.MX part, so neither sandbox
nor any QEMU board which CI runs has them: the tests run on the i.MX93 and
the Colibri iMX8X in the lab. No board with CONFIG_IMX_BOOTAUX or
CONFIG_ARCH_IMX9 has CONFIG_UNIT_TEST, so these cannot be C tests.

Starting a core, stopping one, or preparing one outlives a reset, so none of
that is asked for here. What is left is the argument handling: the usage
message each command shows when an argument is missing, and the checks which
refuse a request before it reaches the firmware or the system controller.
"""

import pytest

# The core numbers the i.MX9 commands list, as their long help shows them
IMX9_CORES = [
    '     <core>:',
    '         0 - CM33',
    '         1 - CM70',
    '         7 - CM71',
    '         8 - CM33 Sync',
]

# Usage message of the i.MX9 bootaux
IMX9_BOOTAUX_USAGE = [
    'bootaux - Start auxiliary core',
    'Usage:',
    'bootaux <address> [<core>]',
    '   - start auxiliary core [<core>] (default 0),',
    '     at address <address> of auxiliary core view',
] + IMX9_CORES

# Usage message of stopaux
STOPAUX_USAGE = [
    'stopaux - Stop auxiliary core',
    'Usage:',
    'stopaux <address> [<core>]',
    '   - stop auxiliary core [<core>] (default 0)',
    '     <address> is ignored, but one must be given',
] + IMX9_CORES

# Usage message of prepaux
PREPAUX_USAGE = [
    'prepaux - prepare auxiliary core',
    'Usage:',
    'prepaux <core>',
    '   - prepare auxiliary core <core>',
] + IMX9_CORES

# Usage message of the bootaux which the other i.MX parts build
IMX_BOOTAUX_USAGE = [
    'bootaux - Start auxiliary core',
    'Usage:',
    'bootaux <address> [<core>]',
    '   - start auxiliary core [<core>] (default 0),',
    '     at address <address>',
]

# What the command says when the core is running, so nothing else is reached
ALREADY_UP = ['## Auxiliary core is already up']

# An address, in hex, in no region any i.MX9 core boots from
BAD_ADDR = '1'

# A core number no i.MX8QXP or i.MX8QM has
BAD_CORE = '5'

def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    A real board's console puts a blank line between the lines of output, so
    drop those.

    Args:
        ubman: U-Boot console
        cmd: Command to run

    Returns:
        list of str: the lines the command printed
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]

@pytest.mark.buildconfigspec('arch_imx9')
@pytest.mark.buildconfigspec('sys_longhelp')
@pytest.mark.notbuildconfigspec('ahab_boot')
def test_bootaux_imx9_usage(ubman):
    """Check that bootaux shows its usage message with no address

    The address is the one argument the command insists on, so leaving it out
    is the only way to the usage message.

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, 'bootaux') == IMX9_BOOTAUX_USAGE
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('arch_imx9')
@pytest.mark.notbuildconfigspec('ahab_boot')
def test_bootaux_imx9_bad_addr(ubman):
    """Check that bootaux refuses an address the core cannot boot from

    The address must lie in DRAM, in the TCM of the core being started, or in
    FlexSPI, all seen as the M core sees them, so address 1 is in none of
    them and the command says so without asking the firmware to start
    anything. A core which something has already started is reported instead,
    before the address is looked at.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, f'bootaux {BAD_ADDR}')
    if lines == ALREADY_UP:
        assert ubman.run_command('echo $?') == '0'
        return

    assert lines == [
        f"Error: Image's address 0x{BAD_ADDR} is invalid",
        '     Address should be memory from M core view,',
        '     For example: 0x1ffe0000 for TCML in secure',
    ]
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('arch_imx9')
@pytest.mark.buildconfigspec('sys_longhelp')
def test_stopaux_usage(ubman):
    """Check that stopaux shows its usage message with no arguments

    The address it asks for is ignored, but one must still be given, so a
    bare stopaux stops nothing.

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, 'stopaux') == STOPAUX_USAGE
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('arch_imx9')
@pytest.mark.buildconfigspec('sys_longhelp')
def test_prepaux_usage(ubman):
    """Check that prepaux shows its usage message without exactly one core

    This command wants its core number, with nothing after it, so both a bare
    prepaux and one with a word too many show the usage message and prepare
    nothing.

    Args:
        ubman: U-Boot console
    """
    for cmd in ('prepaux', 'prepaux 0 0'):
        assert get_lines(ubman, cmd) == PREPAUX_USAGE
        assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('imx_bootaux')
@pytest.mark.buildconfigspec('sys_longhelp')
def test_bootaux_imx_usage(ubman):
    """Check the usage message of the bootaux the other i.MX parts build

    This is a different command from the i.MX9 one, with a long help of its
    own which says nothing about core numbers.

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, 'bootaux') == IMX_BOOTAUX_USAGE
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('imx_bootaux')
@pytest.mark.buildconfigspec('imx8')
def test_bootaux_imx8_bad_core(ubman):
    """Check that bootaux refuses a core number the part does not have

    An i.MX8QXP has an M4 as core 0 and a DSP as core 1, and an i.MX8QM two
    M4s, so core 5 is neither. The number is checked twice, once when asking
    whether the core is running and once when asking for it to be started,
    and both report it, so nothing is powered on.

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, f'bootaux {BAD_ADDR} {BAD_CORE}') == [
        f'Not support this core, ID:{BAD_CORE}',
        f'Not support this core boot up, ID:{BAD_CORE}',
    ]
    assert ubman.run_command('echo $?') == '1'
