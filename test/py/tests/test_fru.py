# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Tests for the fru command

The command parses an IPMI FRU information table out of memory. Its code sits
in the AMD and Xilinx common board directory, so no sandbox build has it:
these tests run on the boards which do, the Zynq Zybo and the ZynqMP Ultra96
being the two the lab holds.

The board-information fields come from 'fru board_gen', so the tests need no
FRU EEPROM and work the same on a board which has none.
"""

import pytest

# Fields which the tests ask 'fru board_gen' to put in the table
MANUFACTURER = 'AMD'
BOARD_NAME = 'KV260'
SERIAL_NO = '12345'
PART_NO = 'ABC-123'
REVISION = '1.0'

# File ID which the command fills in itself
FILE_ID = 'U-Boot generator'

# The board-information area starts just after the eight-byte common header
BOARD_AREA_OFFSET = 8

# Length of the board-information area those fields produce: six bytes of area
# header, a type/length byte and the characters of each of the six fields, a
# 0xc1 end marker and enough padding to reach a multiple of eight bytes
BOARD_AREA_LEN = 56

# Length of the whole table, which is the common header, the board-information
# area and the checksum byte at its end
TABLE_LEN = BOARD_AREA_OFFSET + BOARD_AREA_LEN

# Variables which the command writes
ENV_VARS = ('fru_addr', 'filesize')


def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    The console puts a blank line between the lines of output, so drop those.

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): Command to run

    Returns:
        list of str: Lines of output
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]


def get_env(ubman, var):
    """Read an environment variable

    This uses 'echo' rather than 'printenv', which reports an unset variable
    with a '## Error: ' line that test.py treats as fatal.

    Args:
        ubman (ConsoleBase): U-Boot console
        var (str): Name of the variable to read

    Returns:
        str: Value of the variable, or '' if it is not set
    """
    return ubman.run_command(f'echo ${var}').strip()


def save_env(ubman):
    """Record the variables which the command writes

    Args:
        ubman (ConsoleBase): U-Boot console

    Returns:
        dict: Value of each variable, keyed by its name
    """
    return {var: get_env(ubman, var) for var in ENV_VARS}


def restore_env(ubman, saved):
    """Put the variables back as save_env() found them

    Args:
        ubman (ConsoleBase): U-Boot console
        saved (dict): Value of each variable, keyed by its name
    """
    for var, value in saved.items():
        ubman.run_command(f'setenv {var} {value}'.rstrip())


def get_addr(ubman):
    """Return an address in RAM where a FRU table can be built

    Args:
        ubman (ConsoleBase): U-Boot console

    Returns:
        int: Address to use
    """
    addr = get_env(ubman, 'kernel_addr_r')
    assert addr, 'kernel_addr_r is not set'

    return int(addr, 16)


def board_gen(ubman, addr):
    """Build a table at @addr from the fields above

    Args:
        ubman (ConsoleBase): U-Boot console
        addr (int): Address to build the table at
    """
    assert not get_lines(
        ubman, f'fru board_gen {addr:x} {MANUFACTURER} {BOARD_NAME} '
               f'{SERIAL_NO} {PART_NO} {REVISION}')
    assert ubman.run_command('echo $?') == '0'


@pytest.mark.buildconfigspec('cmd_fru')
def test_fru_base(ubman):
    """Check that a generated table can be captured and shown again"""
    saved = save_env(ubman)
    try:
        addr = get_addr(ubman)
        board_gen(ubman, addr)

        # board_gen says where the table is and how long it is
        assert int(get_env(ubman, 'fru_addr'), 16) == addr
        assert int(get_env(ubman, 'filesize'), 16) == TABLE_LEN

        assert not get_lines(ubman, f'fru capture {addr:x} {TABLE_LEN:x}')
        assert ubman.run_command('echo $?') == '0'

        # capture leaves fru_addr pointing at the board-information area
        assert (int(get_env(ubman, 'fru_addr'), 16) ==
                addr + BOARD_AREA_OFFSET)

        assert get_lines(ubman, 'fru display') == [
            '*****COMMON HEADER*****',
            'Version:1',
            '*** No Internal Area ***',
            '*** No Chassis Info Area ***',
            f'Board Area Offset:{BOARD_AREA_OFFSET}',
            '*** No Product Info Area ***',
            '*** No MultiRecord Area ***',
            '*****BOARD INFO*****',
            'Version:1',
            f'Board Area Length:{BOARD_AREA_LEN}',
            'Time in Minutes from 0:00hrs 1/1/96: 0',
            f' Manufacturer Name: {MANUFACTURER}',
            f' Product Name: {BOARD_NAME}',
            f' Serial No: {SERIAL_NO}',
            f' Part Number: {PART_NO}',
            f' File ID: {FILE_ID}',
            f' Revision Number: {REVISION}',
        ]
        assert ubman.run_command('echo $?') == '0'
    finally:
        restore_env(ubman, saved)


@pytest.mark.buildconfigspec('cmd_fru')
def test_fru_usage(ubman):
    """Check what fru shows when it cannot tell which sub-command is meant"""
    for cmd in ('fru', 'fru bogus'):
        lines = get_lines(ubman, cmd)
        assert lines[0] == 'fru - FRU table info'
        assert lines[1] == 'Usage:'
        assert lines[2] == ('fru capture <addr> <size> - Parse and capture '
                            'FRU table present at')
        assert ubman.run_command('echo $?') == '1'


@pytest.mark.buildconfigspec('cmd_fru')
def test_fru_too_few_args(ubman):
    """Check that a sub-command shows the usage message without its arguments

    Neither sub-command reaches memory or the environment in this case, so
    nothing needs putting back afterwards.
    """
    addr = get_addr(ubman)
    for cmd in (f'fru capture {addr:x}',
                f'fru board_gen {addr:x} {MANUFACTURER}'):
        lines = get_lines(ubman, cmd)
        assert lines[0] == 'fru - FRU table info'
        assert lines[1] == 'Usage:'
        assert ubman.run_command('echo $?') == '1'


@pytest.mark.buildconfigspec('cmd_fru')
def test_fru_capture_bad_args(ubman):
    """Check that capture refuses a buffer or an address it cannot use"""
    addr = get_addr(ubman)

    # A buffer too short to hold even the common header
    assert get_lines(ubman, f'fru capture {addr:x} 4') == [
        'fru_capture Common header out of range',
        "Command 'capture' failed: Error -22",
    ]
    assert ubman.run_command('echo $?') == '1'

    # An address or a size which is not a hex number. The sub-command returns
    # -1, which is the value of CMD_RET_USAGE, so cmd_process_error() passes it
    # through and the usage message appears in place of an error line
    for cmd in ('fru capture xyzzy 40', f'fru capture {addr:x} xyzzy'):
        lines = get_lines(ubman, cmd)
        assert lines[0] == 'fru - FRU table info'
        assert lines[1] == 'Usage:'
        assert ubman.run_command('echo $?') == '1'


@pytest.mark.buildconfigspec('cmd_fru')
@pytest.mark.buildconfigspec('cmd_memory')
def test_fru_capture_checksum(ubman):
    """Check that capture refuses a table whose header checksum is wrong"""
    saved = save_env(ubman)
    try:
        addr = get_addr(ubman)
        board_gen(ubman, addr)

        # Change the version byte, leaving the checksum which covered it
        ubman.run_command(f'mw.b {addr:x} ff 1')

        assert get_lines(ubman, f'fru capture {addr:x} {TABLE_LEN:x}') == [
            'fru_capture Common header CRC error',
            "Command 'capture' failed: Error -22",
        ]
        assert ubman.run_command('echo $?') == '1'
    finally:
        restore_env(ubman, saved)
