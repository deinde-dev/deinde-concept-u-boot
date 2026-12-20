# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Tests for the coreboot commands (cbsysinfo and cbcmos)

Both commands read the sysinfo table which coreboot leaves in memory, so they
need a board which boots U-Boot as a coreboot payload. The tests are gated on
CONFIG_SYS_COREBOOT as well as the command's own symbol, so they skip on
sandbox and on every board which has the command built but is started some
other way.

They are in Python because none of the five boards with these commands can
carry CONFIG_UNIT_TEST, and because the table they report is written by
coreboot rather than by anything U-Boot can set up.

Everything here is read-only: 'cbcmos update', which writes the CMOS-RAM
checksum, is never run.

The assertions check the form of the output rather than the values, since
every field comes from the board's own firmware. The exception is the
timestamp which U-Boot records itself, which the timestamp test looks for.
'cbsysinfo -v' is left out: it dumps the whole coreboot console buffer, tens
of kilobytes of firmware log whose contents nothing here controls.
"""

import re

import pytest

# The first line, giving the table's address, size and record count
RE_HEADER = re.compile(
    r'^Coreboot table at ([0-9a-f]+), size ([0-9a-f]+), '
    r'records ([0-9a-f]+) \(dec (\d+)\), decoded to [0-9a-f]{8,16}'
    r'(, forwarded to [0-9a-f]{8,16})?$')

# A '<name>: <value>' line, with three spaces of indent per nesting level
RE_FIELD = re.compile(r'^ *([A-Za-z][\w /#.-]*?) *: (.*)$')

# A memory-range line: the index, the type and name, then the base and size
RE_MEMRANGE = re.compile(
    r'^ *(\d+): ([0-9a-f]{2}):(\S+) +([0-9a-f]{16}) ([0-9a-f]{16})$')

# A GPIO line: the index, the port, the polarity, the value and the name
RE_GPIO = re.compile(r'^ *(\d+): +(\S+) +(active-low|active-high) +(\d+)')

# A MAC-address line: the index and the six bytes
RE_MAC = re.compile(r'^ *(\d+): ((?:[0-9a-f]{2}:){5}[0-9a-f]{2})$')

# The base-time line, which has no colon since the value is grouped in threes
RE_BASE_TIME = re.compile(r'^Base_time +([\d,]+)$')

# A timestamp line: the grouped value and the name of the event it marks
RE_TSTAMP = re.compile(r'^ +([\d,]+)  (.*\S) *$')

# 'cbcmos check' says nothing when the checksum matches and this when it does
# not, the first value being the stored checksum and the second the calculated
RE_CSUM = re.compile(r'^Checksum ([0-9a-f]{4}) error: calculated ([0-9a-f]{4})$')

# What it says instead where coreboot provides no CMOS checksum range
NO_RANGE = 'No CMOS checksum range in sysinfo table'

# The name the command gives the timestamp which U-Boot records itself
UBOOT_TSTAMP = 'U-Boot start'

# The name the command gives each memory-range type
MEM_NAMES = {
    1: 'ram',
    2: 'reserved',
    3: 'acpi',
    4: 'nvs',
    5: 'unusable',
    6: 'vendor',
    16: 'table',
}

# Fields which the command always shows, whatever the table holds
FIELDS = [
    'CPU KHz', 'Serial I/O port', 'Mem ranges', 'option_table', 'CMOS start',
    'VBNV start', 'VBNV size', 'Framebuffer', 'GPIOs', 'MACs',
    'Multiboot tab', 'CB header', 'CB mainboard', 'vboot handoff', 'SMBIOS',
    'ROM MTRR', 'Tstamp table', 'CBmem cons', 'MRC cache', 'ACPI GNVS',
    'Board ID', 'RAM code', 'WiFi calib', 'Ramoops buff', 'SF size',
    'SF sector', 'SF erase cmd', 'FMAP offset', 'CBFS offset', 'CBFS size',
    'Boot media size', 'MTC start', 'MTC size', 'Chrome OS VPD', 'RSDP',
    'Unimpl.',
]


def get_lines(ubman, cmd):
    """Run a command and return its output as a list of non-empty lines

    The console puts a blank line between the lines of output, so drop those.

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): command to run

    Returns:
        list of str: Lines of output
    """
    return [line for line in ubman.run_command(cmd).splitlines() if line]


def get_dec(value):
    """Decode a number which the command prints with print_dec()

    Anything above 9 is written with a '0d' prefix, to show that it is decimal
    where most of the listing is hexadecimal.

    Args:
        value (str): Value as printed

    Returns:
        int: the number
    """
    return int(value[2:] if value.startswith('0d') else value)


def get_field(line):
    """Return the field name which a listing line gives

    Args:
        line (str): Line of output

    Returns:
        str: Name before the colon, or None if the line is not a field
    """
    match = RE_FIELD.match(line)
    return match.group(1) if match else None


def mask_cursor(lines):
    """Replace the cbmem-console cursor line with its name alone

    The cursor says how much of the coreboot console buffer is in use, so it
    moves as U-Boot prints where the board sends its own output there. Two
    listings from the same boot agree on every other line.

    Args:
        lines (list of str): Lines of output

    Returns:
        list of str: The lines, with the cursor's value dropped
    """
    return ['Cursor' if get_field(line) == 'Cursor' else line
            for line in lines]


def check_usage(ubman, cmd, name, usage):
    """Check that a command shows its usage message

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): command to run
        name (str): name of the command, as it appears in the message
        usage (str): the command's one-line usage string
    """
    lines = get_lines(ubman, cmd)
    assert lines[0] == f'{name} - {usage}'
    assert 'Usage:' in lines


@pytest.mark.buildconfigspec('cmd_cbsysinfo')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbsysinfo_base(ubman):
    """Check that cbsysinfo shows the coreboot sysinfo table"""
    lines = get_lines(ubman, 'cbsysinfo')

    match = RE_HEADER.match(lines[0])
    assert match, f'bad header line {lines[0]!r}'

    # the record count is shown in hex and again in decimal
    assert int(match.group(3), 16) == int(match.group(4))

    # the table has a few records at least, each adding at least one line
    assert int(match.group(4))
    assert len(lines) > len(FIELDS)

    fields = []
    memranges = []
    gpios = []
    macs = []
    for line in lines[1:]:
        if RE_MEMRANGE.match(line):
            memranges.append(line)
        elif RE_GPIO.match(line):
            gpios.append(line)
        elif RE_MAC.match(line):
            macs.append(line)
        else:
            match = RE_FIELD.match(line)
            if match:
                fields.append((match.group(1), match.group(2)))

    names = [name for name, _ in fields]
    for field in FIELDS:
        assert field in names, f'{field} is missing'

    # each list is preceded by a count of what it holds
    values = dict(fields)
    assert get_dec(values['Mem ranges']) == len(memranges)
    assert get_dec(values['GPIOs']) == len(gpios)
    assert get_dec(values['MACs']) == len(macs)

    # coreboot always reports some memory, at least one range of it usable
    assert memranges

    # each range is numbered in turn and named after its type
    types = []
    for i, line in enumerate(memranges):
        match = RE_MEMRANGE.match(line)
        assert int(match.group(1)) == i
        kind = int(match.group(2), 16)
        assert match.group(3) == MEM_NAMES.get(kind, '(unknown)')
        types.append(kind)
    assert 1 in types


@pytest.mark.buildconfigspec('cmd_cbsysinfo')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbsysinfo_tstamp(ubman):
    """Check that 'cbsysinfo -t' adds the timestamps and nothing else

    The timestamps are coreboot's own, bar the one U-Boot records in
    arch_cpu_init(), so there is nothing here to check their values against.
    The listing is another matter: it must be the plain listing with the
    timestamp block inserted after the pointer to the table and nothing else,
    which is what shows that the console buffer is left out.
    """
    plain = get_lines(ubman, 'cbsysinfo')
    lines = get_lines(ubman, 'cbsysinfo -t')
    assert get_lines(ubman, 'echo $?') == ['0']

    pos = [get_field(line) for line in plain].index('Tstamp table')
    extra = len(lines) - len(plain)
    assert extra >= 0

    # the listing is the same up to the pointer to the timestamp table
    assert lines[:pos + 1] == plain[:pos + 1]

    # and the same again after the block which the option adds
    assert mask_cursor(lines[pos + 1 + extra:]) == mask_cursor(plain[pos + 1:])

    if not int(RE_FIELD.match(plain[pos]).group(2), 16):
        # coreboot provides no timestamp table on this board
        assert not extra
        return

    # the block gives the base time, the tick frequency, then the entries
    block = lines[pos + 1:pos + 1 + extra]
    assert len(block) > 2
    assert RE_BASE_TIME.match(block[0]), f'bad base-time line {block[0]!r}'
    assert get_field(block[1]) == 'Tick MHz'
    assert get_dec(RE_FIELD.match(block[1]).group(2)) >= 0

    stamps = []
    names = []
    for line in block[2:]:
        match = RE_TSTAMP.match(line)
        assert match, f'bad timestamp line {line!r}'
        stamp = int(match.group(1).replace(',', ''))

        # the table holds each offset from the base time as an unsigned value,
        # and coreboot times a few entries on some boards from before that,
        # so read such an entry back as the negative offset it is
        if stamp >= 1 << 63:
            stamp -= 1 << 64
        stamps.append(stamp)
        names.append(match.group(2))

    # U-Boot adds this entry itself when it starts, after everything coreboot
    # times, so the table it reads back ends with it and nothing is later. The
    # entries before it are coreboot's and need not be in order.
    assert names[-1] == UBOOT_TSTAMP
    assert stamps[-1] == max(stamps)


@pytest.mark.buildconfigspec('cmd_cbsysinfo')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbsysinfo_usage(ubman):
    """Check that cbsysinfo refuses an unknown option and a stray argument"""
    for cmd in ['cbsysinfo -x', 'cbsysinfo extra', 'cbsysinfo -t extra']:
        check_usage(ubman, cmd, 'cbsysinfo', 'Show coreboot sysinfo table')


@pytest.mark.buildconfigspec('cmd_cbcmos')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbcmos_check(ubman):
    """Check that 'cbcmos check' reports on the CMOS-RAM checksum

    What the command can say depends on the board's firmware, so this checks
    each of the three documented outcomes rather than insisting on one of
    them: the range is missing, the checksum matches and nothing is said, or
    a line gives both checksums.
    """
    lines = get_lines(ubman, 'cbcmos check')
    if lines == [NO_RANGE]:
        # coreboot provides no CMOS checksum range on this board
        assert get_lines(ubman, 'echo $?') == ['1']
    elif lines:
        assert len(lines) == 1
        match = RE_CSUM.match(lines[0])
        assert match, f'bad checksum line {lines[0]!r}'
        assert match.group(1) != match.group(2)
        assert get_lines(ubman, 'echo $?') == ['1']
    else:
        assert get_lines(ubman, 'echo $?') == ['0']

    # the command only reads, so it says the same thing the second time
    assert get_lines(ubman, 'cbcmos check') == lines


@pytest.mark.buildconfigspec('cmd_cbcmos')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbcmos_baddev(ubman):
    """Check that 'cbcmos check' reports an RTC device it cannot find"""
    lines = get_lines(ubman, 'cbcmos check nosuchrtc')
    assert len(lines) == 1
    assert lines[0].startswith('Failed to get RTC device: -')
    assert get_lines(ubman, 'echo $?') == ['1']


@pytest.mark.buildconfigspec('cmd_cbcmos')
@pytest.mark.buildconfigspec('sys_coreboot')
def test_cbcmos_usage(ubman):
    """Check that cbcmos refuses a missing or unknown sub-command"""
    for cmd in ['cbcmos', 'cbcmos bad', 'cbcmos check one two']:
        check_usage(ubman, cmd, 'cbcmos', 'coreboot CMOS RAM')
