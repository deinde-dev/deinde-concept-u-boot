# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the ele_info and v2x_status commands

Both commands ask the EdgeLock Enclave of an i.MX9 part about itself, so
neither sandbox nor any QEMU board which CI runs has them: the tests run on
the i.MX93 board in the lab. Both only read from the ELE, so nothing they do
survives a reset.
"""

import re
import pytest

# Blocks of bytes ele_info prints, with the number of dump lines in each
ELE_BLOCKS = [
    ('UID', 1),
    ('SHA256 ROM PATCH', 2),
    ('SHA FW', 2),
    ('OEM SRKH', 4),
]

# How many dump lines the post-quantum key hash takes
PQC_LINES = 4

# A print_buffer() line: an offset, four 32-bit words and the ASCII column
DUMP_RE = re.compile(r'^([0-9a-f]{8}):((?: [0-9a-f]{8}){4})  (.{0,16})$')

# Bytes each dump line shows
LINE_BYTES = 16

def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    A real console puts a blank line between the lines of output, and both
    commands print blank lines of their own, so drop those.

    Args:
        ubman: U-Boot console
        cmd: Command to run

    Returns:
        list of str: the lines the command printed
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]

def check_dump(lines, pos, count):
    """Check a block of print_buffer() output

    Args:
        lines: list of str: the lines the command printed
        pos: Index of the first dump line of the block
        count: Number of dump lines the block has

    Returns:
        int: Index of the line after the block
    """
    for i in range(count):
        mat = DUMP_RE.match(lines[pos])
        assert mat, f'malformed dump line {lines[pos]!r}'

        # Each block starts its offset again at zero
        assert int(mat.group(1), 16) == i * LINE_BYTES
        pos += 1
    return pos

@pytest.mark.buildconfigspec('arch_imx9')
def test_ele_info(ubman):
    """Check the report the ele_info command prints

    The identifier, the hashes and the lifecycle differ from part to part and
    from board to board, so check the form of the report: the two header
    values, each block of bytes with its heading, the state, and the
    post-quantum key hash where the firmware returns it.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'ele_info')
    assert ubman.run_command('echo $?') == '0'

    # The part answers with its own identifier and lifecycle, never zero
    mat = re.match(r'^SOC: 0x([0-9a-f]+)$', lines[0])
    assert mat, f'malformed SOC line {lines[0]!r}'
    assert int(mat.group(1), 16)

    mat = re.match(r'^LC: 0x([0-9a-f]+)$', lines[1])
    assert mat, f'malformed LC line {lines[1]!r}'
    assert int(mat.group(1), 16)

    pos = 2
    for name, count in ELE_BLOCKS:
        assert lines[pos] == f'{name}:'
        pos = check_dump(lines, pos + 1, count)

    assert re.match(r'^STATE: 0x[0-9a-f]+$', lines[pos]), \
        f'malformed STATE line {lines[pos]!r}'
    pos += 1

    # Only firmware which answers with the full structure has this block
    if pos < len(lines):
        assert lines[pos] == 'OEM PQC SRKH:'
        pos = check_dump(lines, pos + 1, PQC_LINES)

    assert pos == len(lines), f'unexpected output {lines[pos:]}'

@pytest.mark.buildconfigspec('imx91', 'imx93')
def test_v2x_status_none(ubman):
    """Check what v2x_status reports on a part with no V2X block

    i.MX91 and i.MX93 have none, so the command says so and fails without
    asking the ELE anything.

    Args:
        ubman: U-Boot console
    """
    assert get_lines(ubman, 'v2x_status') == ['No V2X supported']
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('arch_imx9')
@pytest.mark.notbuildconfigspec('imx91')
@pytest.mark.notbuildconfigspec('imx93')
def test_v2x_status(ubman):
    """Check the three values v2x_status prints on a part with a V2X block

    The command does not interpret any of them, so check that each line
    carries a value and nothing else follows.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'v2x_status')
    assert ubman.run_command('echo $?') == '0'

    names = ['V2X state', 'V2X power state', 'V2X err code']
    assert len(lines) == len(names)
    for name, line in zip(names, lines):
        assert re.match(rf'^{name}: 0x[0-9a-f]+$', line), \
            f'malformed line {line!r}'
