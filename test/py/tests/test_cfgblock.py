# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the cfgblock command

The command handles the Toradex config block, which only a Toradex module
carries, so neither sandbox nor any QEMU board which CI runs has it: the tests
run on the Colibri iMX8X in the lab. No board with CONFIG_TDX_CFG_BLOCK has
CONFIG_UNIT_TEST, so these cannot be C tests.

Only 'cfgblock reload' is tested, since it is the one path which reads: every
other one writes the module's identity, which outlives a reset, so the tests
never run 'cfgblock create'.
"""

import pytest

# The first line the usage message shows, and the lines of the long help
USAGE = [
    'cfgblock - Toradex config block handling commands',
    'Usage:',
    'cfgblock create [-y] [barcode] - (Re-)create Toradex config block',
    'cfgblock create carrier [-y] [barcode] - (Re-)create Toradex Carrier '
    'config block',
    'cfgblock reload - Reload Toradex config block from flash',
]

def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    A real board's console puts a blank line between the lines of output, so
    drop those.

    Args:
        ubman -- U-Boot console
        cmd -- command to run

    Return:
        list of str: the lines the command printed
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]

@pytest.mark.buildconfigspec('tdx_cfg_block')
def test_cfgblock_reload(ubman):
    """Check that reloading the config block says nothing and succeeds

    The module's block is written on the production line, so reading it again
    reports nothing at all. A module whose block is missing or damaged says so
    instead, which this checks for as well, since the command's own report is
    then what tells a reader which happened.

    Args:
        ubman -- U-Boot console
    """
    lines = get_lines(ubman, 'cfgblock reload')
    if lines:
        assert len(lines) == 1
        assert lines[0].startswith('Failed to reload Toradex config block: ')
        assert ubman.run_command('echo $?') == '1'
        pytest.skip('module has no valid Toradex config block')

    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('tdx_cfg_block')
@pytest.mark.buildconfigspec('sys_longhelp')
def test_cfgblock_usage(ubman):
    """Check that the command shows its usage message without a sub-command

    Args:
        ubman -- U-Boot console
    """
    for cmd in ('cfgblock', 'cfgblock show'):
        assert get_lines(ubman, cmd) == USAGE
        assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('tdx_cfg_block')
@pytest.mark.buildconfigspec('sys_longhelp')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_cfgblock_reload_stray(ubman):
    """Check that reload refuses an argument of its own

    The sub-command takes nothing after it, so an argument there is a
    mistake. The check is under CONFIG_CMD_ARG_CHECK, since without it the
    argument is simply ignored.

    Args:
        ubman -- U-Boot console
    """
    assert get_lines(ubman, 'cfgblock reload extra') == USAGE
    assert ubman.run_command('echo $?') == '1'
