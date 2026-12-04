# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Test the terminal command"""

import pytest

@pytest.mark.buildconfigspec('cmd_terminal')
@pytest.mark.boardspec('sandbox')
def test_terminal(ubman):
    """Check that the terminal passes keys on and leaves on '~.'

    test/cmd/terminal.c drives the same session through the console record
    buffer; this one types on a real terminal. The terminal connects to the
    test devicetree's loopback port, whose output comes back as its input, so
    each key typed comes back to the console.

    Args:
        ubman: U-Boot console
    """
    ubman.run_command('terminal serial-loop', wait_for_prompt=False)
    ubman.expect(['Entering terminal mode for port serial-loop'])
    ubman.expect(["Use '~.' to leave the terminal and get back to u-boot"])

    # a key goes to the port and comes back
    ubman.run_command(cmd='A', wait_for_echo=False, send_nl=False,
                      wait_for_prompt=False)
    ubman.expect(['A'])

    # the tilde is shown with a reminder and the period leaves the terminal
    response = ubman.run_command(cmd='~.', wait_for_echo=False, send_nl=False)
    assert '[u-boot]~.' in response

    response = ubman.run_command('echo $?')
    assert response == '0'
