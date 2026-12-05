# SPDX-License-Identifier: GPL-2.0+
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Test the cli command, which chooses the shell parser at runtime

A successful 'cli set' starts a fresh command loop and never returns, so no
unit test can call it. Driving the console works, since the new loop shows its
prompt just as the old one does.
"""

import pytest

pytestmark = pytest.mark.buildconfigspec('hush_selectable')

def test_cli_set(ubman):
    """Switch to the modern parser and back again"""
    assert ubman.run_command('cli get').strip() == 'old'
    try:
        ubman.run_command('cli set modern')
        assert ubman.run_command('cli get').strip() == 'modern'

        # check that the new parser really is the one running commands
        assert ubman.run_command('echo hello').strip() == 'hello'
    finally:
        ubman.run_command('cli set old')
    assert ubman.run_command('cli get').strip() == 'old'
