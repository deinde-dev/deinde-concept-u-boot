# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the i.MX8 boottype and snvs_sec_status commands

Both commands talk to the system controller of an i.MX8 part, which neither
sandbox nor any QEMU board which CI runs has, so the tests run on the Colibri
iMX8X board in the lab. Both only read: boottype asks which container the part
booted from and snvs_sec_status reads the pads, fuses and registers behind the
tamper detectors, so nothing they do survives a reset.
"""

import re
import pytest

# Pads the listing shows, SC_P_CSI_D00 to SC_P_CSI_VSYNC
PINS = list(range(136, 146))

# Fuses the listing shows, in the order do_snvs_sec_status() reads them
FUSES = [14, 30, 31, 260, 261, 262, 263, 768]

# SNVS registers, as (offset, number of consecutive registers read)
SNVS = [
    (0x0, 1), (0x34, 1),
    (0xc, 1), (0x10, 1), (0x18, 1), (0x40, 1),
    (0x48, 2), (0x4c, 1), (0xa4, 1),
    (0x44, 3), (0xe0, 1), (0xe4, 1), (0xe8, 2),
    (0x3c, 1), (0x5c, 2), (0x64, 1), (0xf8, 2),
]

# DGO registers, by their offset
DGO = [0x0, 0x10, 0x20, 0x30, 0x40, 0x50]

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

def check_values(lines, kind, ids, base=10, counts=None):
    """Check one section of the snvs_sec_status listing

    Each item is reported either as its value or, where the system controller
    refuses the read, as a failure naming the same item, so check the item
    this line is about and the form of whatever it says about it. A failure
    always names the item in decimal, where a value line uses the section's
    own base.

    Args:
        lines: list of str: the section's lines, without its heading
        kind: str: what the section reports ('Pin', 'Fuse', 'SNVS', 'DGO')
        ids: list of int: the items the section covers, in order
        base: int: base the section names an item in
        counts: list of int: how many words each line shows, or None for one
    """
    assert len(lines) == len(ids)
    for idx, (item, line) in enumerate(zip(ids, lines)):
        if line.startswith('Failed'):
            assert line == f'Failed to read {kind} {item}'
            continue
        mat = re.match(r'^- (\w+) ([0-9a-f]+)(?:\((\d+)\))?: ([0-9a-f ]+)$',
                       line)
        assert mat, f'malformed line {line!r}'
        assert mat.group(1) == kind
        assert int(mat.group(2), base) == item

        if counts:
            num = counts[idx]
            assert int(mat.group(3)) == num
        else:
            num = 1
            assert not mat.group(3)

        words = mat.group(4).split()
        assert len(words) == num
        for word in words:
            assert re.fullmatch(r'[0-9a-f]{8}', word), \
                f'malformed value {word!r}'

@pytest.mark.buildconfigspec('arch_imx8')
def test_boottype_cmd(ubman):
    """Check that the boottype command reports the container the part booted

    The value depends on how the part came up, so check that it is one of the
    five the command can report and that both forms of the command agree on
    it.

    Args:
        ubman: U-Boot console
    """
    old = ubman.run_command('echo $boottype')
    try:
        assert get_lines(ubman, 'boottype') == []
        assert ubman.run_command('echo $?') == '0'

        boottype = ubman.run_command('echo $boottype')
        assert boottype in ['0', '1', '2', '3', '4']

        assert get_lines(ubman, 'boottype print') == \
            [f'Boottype: {boottype}']
        assert ubman.run_command('echo $?') == '0'

        # A stray argument is refused only where the check is built
        if ubman.config.buildconfig.get('config_cmd_arg_check', 'n') == 'y':
            lines = get_lines(ubman, 'boottype print again')
            assert lines[0] == 'boottype - save current boot-container in ' \
                'env variable \'boottype\''
            assert ubman.run_command('echo $?') == '1'
    finally:
        if old:
            ubman.run_command(f'setenv boottype {old}')
        else:
            ubman.run_command('setenv boottype')

@pytest.mark.buildconfigspec('imx_snvs_sec_sc')
def test_snvs_sec_status_cmd(ubman):
    """Check the listing the snvs_sec_status command prints

    The values differ from board to board and from part to part, so check the
    four sections, the items each one covers and the form of every line.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'snvs_sec_status')

    # The command fails if the system controller refused any of its reads
    failed = any(line.startswith('Failed') for line in lines)
    assert ubman.run_command('echo $?') == ('1' if failed else '0')

    # Each section's heading, followed by one line per item
    headings = [idx for idx, line in enumerate(lines) if line.endswith(':')]
    assert [lines[idx] for idx in headings] == \
        ['Pins:', 'Fuses:', 'SNVS:', 'DGO:']
    assert headings == [0, 1 + len(PINS), 2 + len(PINS) + len(FUSES),
                        3 + len(PINS) + len(FUSES) + len(SNVS)]

    check_values(lines[1:headings[1]], 'Pin', PINS)
    check_values(lines[headings[1] + 1:headings[2]], 'Fuse', FUSES)
    check_values(lines[headings[2] + 1:headings[3]], 'SNVS',
                 [reg for reg, nb in SNVS], base=16,
                 counts=[nb for reg, nb in SNVS])
    check_values(lines[headings[3] + 1:], 'DGO', DGO, base=16)
