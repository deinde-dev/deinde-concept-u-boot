# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the hob and fsp commands

Both read what the firmware running before U-Boot left behind on an x86
board, so neither sandbox nor any QEMU board which CI runs carries them: the
tests run on the Intel Minnowboard MAX and the Chromebook Coral in the lab.
No board with CONFIG_USE_HOB has CONFIG_UNIT_TEST, so these cannot be C
tests. Both commands only print, so nothing they do survives a reset.
"""

import re
import pytest

# 'HOB list address: 0x79f1e000'
RE_LIST_ADDR = r'^HOB list address: 0x[0-9a-f]{8}$'

# '#  | Address  | Type      | Len  |                                 GUID'
RE_HEADING = r'^#  \| Address  \| Type      \| Len  \| +GUID$'

# '---|----------|-----------|------|-------------------------------------'
RE_SEPARATOR = r'^---\|----------\|-----------\|------\|-+$'

# '00 | 79f1e000 | Hand-off  | 0038 |                        Not Available'
# The number is printed with %02x, so a board with more than 255 records uses
# a wider field for the rest of its listing
RE_RECORD = r'^([0-9a-f]{2,}) \| [0-9a-f]{8} \| .{9} \| [0-9a-f]{4} \| +\S'

# '     base = 00000000, len = 7a000000, end = 7a000000, type = 0 (System)'
RE_DETAIL = (r'^ +base = [0-9a-f]{8,16}, len = [0-9a-f]{8,16}, '
             r'end = [0-9a-f]{8,16}, type = \d+ \(.+\)$')

# 'Header : sign FSPH, size 40, rev 1'
RE_HDR_LEN = r'^Header : sign FSPH, size ([0-9a-f]+), rev \d+$'

# '	TempRamInit : ffff74c5'
RE_ENTRY = r'^\s+(\S+)\s+: ([0-9a-f]{8})$'

# Size of each offset field in the information header
ENTRY_SIZE = 4

# Offset within the information header of each entry point the command can
# show. The header has grown with each revision of the FSP specification, so
# an offset is there only where the header's own length reaches the end of it
ENTRY_OFFSET = {
    'TempRamInit': 0x30,
    'FspInit': 0x34,
    'FspNotify': 0x38,
    'MemoryInit': 0x3c,
    'TempRamExit': 0x40,
    'SiliconInit': 0x44,
}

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

def check_listing(lines):
    """Check the three lines every hob listing starts with

    Args:
        lines -- lines the command printed

    Return:
        list of str: the lines after the heading
    """
    assert re.match(RE_LIST_ADDR, lines[0])
    assert re.match(RE_HEADING, lines[1])
    assert re.match(RE_SEPARATOR, lines[2])

    return lines[3:]

@pytest.mark.buildconfigspec('use_hob')
def test_hob_base(ubman):
    """Check the HOB listing

    The records come from the firmware which ran before U-Boot, so their
    number, order and contents differ from board to board: check the form of
    each line and that the records are numbered from zero.

    Args:
        ubman -- U-Boot console
    """
    records = check_listing(get_lines(ubman, 'hob'))
    assert records
    for seq, line in enumerate(records):
        match = re.match(RE_RECORD, line)
        assert match, line
        assert int(match.group(1), 16) == seq
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('use_hob')
def test_hob_seq(ubman):
    """Check that a record number selects that record alone

    Args:
        ubman -- U-Boot console
    """
    records = check_listing(get_lines(ubman, 'hob 0'))
    assert len(records) == 1
    assert re.match(RE_RECORD, records[0]).group(1) == '00'
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('use_hob')
def test_hob_missing(ubman):
    """Check that a record number which no record has lists nothing

    The number of records differs from board to board, so ask for the one
    after the last. The command reports what it finds, so this is not an
    error.

    Args:
        ubman -- U-Boot console
    """
    seq = len(check_listing(get_lines(ubman, 'hob')))
    assert not check_listing(get_lines(ubman, f'hob {seq:x}'))
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('use_hob')
def test_hob_verbose(ubman):
    """Check that -v adds the detail of each resource descriptor

    Only the resource descriptor has anything to show, so the listing gains a
    line for each of those and nothing for the other types.

    Args:
        ubman -- U-Boot console
    """
    plain = check_listing(get_lines(ubman, 'hob'))
    verbose = check_listing(get_lines(ubman, 'hob -v'))
    records = [line for line in verbose if re.match(RE_RECORD, line)]
    details = [line for line in verbose if not re.match(RE_RECORD, line)]
    assert len(records) == len(plain)
    for line in details:
        assert re.match(RE_DETAIL, line), line
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('use_hob')
def test_hob_usage(ubman):
    """Check that too many arguments show the usage message

    The command takes an option and a record number and nothing more.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('hob -v 1 2')
    assert 'hob - Show Hand-Off Block (HOB) information' in output
    assert 'Usage:' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('have_fsp')
def test_fsp_hdr(ubman):
    """Check the FSP information header

    The revisions, the image id, the addresses and the sizes all come out of
    the blob, so check the form of each line. The signature is the one field
    every FSP has the same.

    On FSP 2.x the blob is copied to RAM for silicon init and U-Boot may use
    that memory afterwards, so on some boards there is no header left to
    show; check that the command says so rather than printing rubbish.

    Args:
        ubman -- U-Boot console
    """
    lines = get_lines(ubman, 'fsp hdr')
    if re.match(r'^No FSP header at 0x[0-9a-f]+$', lines[0]):
        assert ubman.run_command('echo $?') == '1'
        return

    assert re.match(r'^FSP    : binary [0-9a-f]{8}, header [0-9a-f]{8}$',
                    lines[0])
    assert re.match(r'^Header : sign FSPH, size [0-9a-f]+, rev \d+$', lines[1])
    assert re.match(r'^Image  : rev [0-9.]+, id \S+, addr [0-9a-f]{8}, '
                    r'size [0-9a-f]+$', lines[2])
    assert [line for line in lines if re.match(r'^VPD    : addr [0-9a-f]{8}, '
                                               r'size [0-9a-f]+$', line)]
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('have_fsp')
def test_fsp_hdr_entries(ubman):
    """Check each entry point against the length of the header

    A blob built for an older revision of the specification has a shorter
    header, whose last fields are missing: the Bay Trail blob declares 0x40
    bytes, so the offsets for TempRamExit and SiliconInit, at 0x40 and 0x44,
    are not part of it. The command must leave such a field out rather than
    show whatever follows the header in the blob.

    The length differs from blob to blob, so take it from the command's own
    output.

    Args:
        ubman -- U-Boot console
    """
    lines = get_lines(ubman, 'fsp hdr')
    if re.match(r'^No FSP header at 0x[0-9a-f]+$', lines[0]):
        pytest.skip('this board has no FSP header left to show')

    match = re.match(RE_HDR_LEN, lines[1])
    assert match, lines[1]
    hdr_len = int(match.group(1), 16)
    for line in lines:
        entry = re.match(RE_ENTRY, line)
        if not entry:
            continue
        name = entry.group(1)
        assert name in ENTRY_OFFSET, line
        assert hdr_len >= ENTRY_OFFSET[name] + ENTRY_SIZE, line
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('have_fsp')
def test_fsp_usage(ubman):
    """Check that the command shows its usage message without 'hdr'

    Args:
        ubman -- U-Boot console
    """
    for cmd in ('fsp', 'fsp nosuchthing', 'fsp hdr extra'):
        output = ubman.run_command(cmd)
        assert 'hdr - Print FSP header information' in output
        assert 'Usage:' in output
        assert ubman.run_command('echo $?') == '1'
