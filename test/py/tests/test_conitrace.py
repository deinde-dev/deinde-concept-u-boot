# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Test the conitrace command"""

import pytest

@pytest.mark.buildconfigspec('cmd_conitrace')
def test_conitrace(ubman):
    """Check that conitrace shows the code of each key it reads

    The command drops whatever is already waiting on the console input and
    then reads keys until 'x' arrives, so it cannot be driven from a C test:
    nothing can type a key once the command is running.

    Args:
        ubman: U-Boot console
    """
    ubman.run_command('conitrace', wait_for_prompt=False)
    ubman.expect(['Waiting for your input'])
    ubman.expect(["To terminate type 'x'"])

    # 'B' is 0x42 and 'x' is 0x78; both are traced, since a key arriving
    # within a few milliseconds of another is part of a sequence. The line
    # ends once the pause is seen.
    ubman.run_command(cmd='Bx', wait_for_echo=False, send_nl=False,
                      wait_for_prompt=False)
    ubman.expect(['42 78 '])
    ubman.expect(['\r\n'])

    # a lone 'x' ends the command
    ubman.run_command(cmd='x', wait_for_echo=False, send_nl=False)

    response = ubman.run_command('echo $?')
    assert response == '0'

@pytest.mark.buildconfigspec('cmd_conitrace')
def test_conitrace_opt(ubman):
    """Check that an option is refused before the command runs

    Args:
        ubman: U-Boot console
    """
    response = ubman.run_command('conitrace -x')
    assert 'conitrace - trace console input' in response

    response = ubman.run_command('echo $?')
    assert response == '1'
