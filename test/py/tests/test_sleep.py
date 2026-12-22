# SPDX-License-Identifier: GPL-2.0
# Copyright (c) 2016, NVIDIA CORPORATION. All rights reserved.

import pytest
import time

"""
Note: This test doesn't rely on boardenv_* configuration values but they can
change test behavior.

# Setup env__sleep_accurate to False if time is not accurate on your platform
env__sleep_accurate = False

# Setup env__sleep_time time in seconds board is set to sleep
env__sleep_time = 3

# Setup env__sleep_margin set a margin for any system overhead
env__sleep_margin = 0.25

"""

@pytest.mark.slow
def test_sleep(ubman):
    """Test the sleep command, and validate that it sleeps for approximately
    the correct amount of time."""

    sleep_skip = ubman.config.env.get('env__sleep_accurate', True)
    if not sleep_skip:
        pytest.skip('sleep is not accurate')

    if ubman.config.buildconfig.get('config_cmd_sleep', 'n') != 'y':
        pytest.skip('sleep command not supported')

    # 3s isn't too long, but is enough to cross a few second boundaries.
    sleep_time = ubman.config.env.get('env__sleep_time', 3)
    sleep_margin = ubman.config.env.get('env__sleep_margin', 0.25)

    # The sleep is timed with the host clock, so the result includes the
    # console round trip as well as the board's own timing. Measure the
    # round trip with an empty command, which takes no time on the board,
    # and use the smaller of two samples so that one delayed reply does
    # not inflate it
    tstart = time.time()
    ubman.run_command('')
    tmid = time.time()
    ubman.run_command('')
    baseline = min(tmid - tstart, time.time() - tmid)

    tstart = time.time()
    ubman.run_command('sleep %d' % sleep_time)
    tend = time.time()
    elapsed = tend - tstart

    # Check the lower bound on the raw time, so that a fast board timer
    # cannot hide behind a large baseline
    assert elapsed >= (sleep_time - 0.01)
    if not ubman.config.gdbserver:
        # margin is hopefully enough to account for any board-side
        # overhead; the baseline accounts for the console round trip
        assert elapsed - baseline < (sleep_time + sleep_margin), \
            f'sleep took {elapsed:.3f}s, console round trip {baseline:.3f}s'

@pytest.mark.buildconfigspec("cmd_time")
@pytest.mark.slow
def test_time(ubman):
    """Test the time command, and validate that it gives approximately the
    correct amount of command execution time."""

    sleep_skip = ubman.config.env.get("env__sleep_accurate", True)
    if not sleep_skip:
        pytest.skip("sleep is not accurate")

    sleep_time = ubman.config.env.get("env__sleep_time", 10)
    sleep_margin = ubman.config.env.get("env__sleep_margin", 0.25)
    output = ubman.run_command("time sleep %d" % sleep_time)
    execute_time = float(output.split()[1])
    assert sleep_time >= (execute_time - 0.01)
    if not ubman.config.gdbserver:
        # margin is hopefully enough to account for any system overhead.
        assert sleep_time < (execute_time + sleep_margin)
