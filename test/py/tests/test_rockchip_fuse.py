# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the Rockchip dump_efuse and dump_otp commands

Both commands show the whole of a Rockchip part's fuses as a hex dump, one
through the e-fuse block of the older SoCs and the other through the OTP
controller of the newer ones. Neither sandbox nor any QEMU board which CI runs
has either, so the tests run on the lab's Rock 2 (RK3288, e-fuse) and Rock 3A
(RK3568, OTP). Both commands only read, so nothing they do survives a reset.
"""

import re
import pytest

# Block sizes the e-fuse driver knows, in bytes: 32 on the RK3036, RK3066A,
# RK3188, RK3228, RK3288 and RK3328, 64 on the RK3128 and 128 on the RK3399
EFUSE_SIZES = [0x20, 0x40, 0x80]

# Block sizes the OTP driver knows, in bytes: 64 on the PX30, RK3308 and
# RV1126, 128 on the RK3506, RK3528 and RK3568, 256 on the RK3576 and 1024 on
# the RK3588
OTP_SIZES = [0x40, 0x80, 0x100, 0x400]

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

def check_dump(lines, sizes):
    """Check a hex dump of a whole fuse block

    What the fuses hold is the part's own, so check the form of every line,
    that the offsets run from zero in steps of four, and that the dump stops
    where the driver says the block ends.

    Args:
        lines: list of str: the lines the command printed
        sizes: list of int: block sizes the driver knows, in bytes
    """
    assert lines
    for idx, line in enumerate(lines):
        # A line is '00000000: 00 00 00 00  ....', with the printable form of
        # the four bytes at the end. Allow for a space there being stripped
        mat = re.match(
            r'^([0-9a-f]{8}):((?: [0-9a-f]{2}){4}) {0,2}([ -~]{0,4})$', line)
        assert mat, f'malformed line {line!r}'
        assert int(mat.group(1), 16) == idx * 4
    assert len(lines) * 4 in sizes, \
        f'{len(lines) * 4} bytes dumped, expected one of {sizes}'

@pytest.mark.buildconfigspec('cmd_dump_efuse')
def test_dump_efuse_cmd(ubman):
    """Check the hex dump the dump_efuse command prints

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'dump_efuse')
    assert ubman.run_command('echo $?') == '0'
    check_dump(lines, EFUSE_SIZES)

    # Nothing can write the fuses, so a second dump must read the same values
    assert get_lines(ubman, 'dump_efuse') == lines

    # The command takes no arguments, so a stray one shows the usage message
    assert get_lines(ubman, 'dump_efuse extra')[0] == \
        'dump_efuse - Dump the content of the efuse'
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_dump_otp')
def test_dump_otp_cmd(ubman):
    """Check the hex dump the dump_otp command prints

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'dump_otp')
    assert ubman.run_command('echo $?') == '0'
    check_dump(lines, OTP_SIZES)

    # Nothing can write the fuses, so a second dump must read the same values
    assert get_lines(ubman, 'dump_otp') == lines

    # The command takes no arguments, so a stray one shows the usage message
    assert get_lines(ubman, 'dump_otp extra')[0] == \
        'dump_otp - Dump the content of the otp'
    assert ubman.run_command('echo $?') == '1'
