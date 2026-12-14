# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Tests for the reginfo command

The command reads the registers of the SoC it runs on, so it has no sandbox
version: these tests run on the PowerPC boards which carry it, qemu-ppce500
being the one CI boots.
"""

import re

import pytest

# A TLB1 entry as print_tlbcam() shows it
TLB_RE = re.compile(r'^entry (\d\d): V: ([01]) EPN 0x([0-9a-f]{8}) '
                    r'RPN 0x([0-9a-f]+) size:(\d+(?:\.\d)? (?:Bytes|[KMGTPE]iB))$')

# A size suffix as format_size() writes it
UNITS = {'Bytes': 1, 'KiB': 1 << 10, 'MiB': 1 << 20, 'GiB': 1 << 30,
         'TiB': 1 << 40, 'PiB': 1 << 50, 'EiB': 1 << 60}


def size_to_bytes(text):
    """Convert a size as format_size() writes it into a number of bytes

    Args:
        text (str): Size to convert, e.g. '64 MiB'

    Returns:
        int: Size in bytes
    """
    num, unit = text.split()

    return int(float(num) * UNITS[unit])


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


def get_tlb_entries(ubman):
    """Read the TLB entries which reginfo shows

    Args:
        ubman (ConsoleBase): U-Boot console

    Returns:
        list of tuple: One entry per TLB entry, each holding:
            bool: True if the entry is valid
            int: Effective page number
            int: Real page number
            int: Size of the region in bytes
    """
    lines = get_lines(ubman, 'reginfo')
    assert lines[0] == 'TLBCAM entries'

    entries = []
    for seq, line in enumerate(lines[1:]):
        mat = TLB_RE.match(line)
        if not mat:
            break
        assert int(mat.group(1)) == seq
        entries.append((mat.group(2) == '1', int(mat.group(3), 16),
                        int(mat.group(4), 16), size_to_bytes(mat.group(5))))

    # The core has at least the entries which map U-Boot itself
    assert len(entries) > 1

    return entries


@pytest.mark.buildconfigspec('cmd_reginfo')
def test_reginfo_option(ubman):
    """Check that reginfo refuses an option"""
    lines = get_lines(ubman, 'reginfo -x')
    assert lines[0] == 'reginfo - print register information'
    assert lines[1] == 'Usage:'
    assert lines[2].strip() == 'reginfo'
    assert ubman.run_command('echo $?') == '1'


@pytest.mark.buildconfigspec('cmd_reginfo')
@pytest.mark.buildconfigspec('mpc85xx')
def test_reginfo_tlb(ubman):
    """Check the TLB entries which reginfo shows"""
    entries = get_tlb_entries(ubman)

    # The entries which map U-Boot are set up before the prompt appears
    assert [entry for entry in entries if entry[0]]

    # U-Boot runs from the monitor base, so some entry must cover it
    base = ubman.config.buildconfig.get('config_sys_monitor_base')
    if base:
        addr = int(base, 0)
        covered = [epn for valid, epn, _, size in entries
                   if valid and epn <= addr < epn + size]
        assert covered, f'no TLB entry covers {addr:#x}'


@pytest.mark.buildconfigspec('cmd_reginfo')
@pytest.mark.buildconfigspec('mpc85xx')
@pytest.mark.buildconfigspec('fsl_lbc')
def test_reginfo_lbc(ubman):
    """Check the local bus controller registers which reginfo shows"""
    lines = get_lines(ubman, 'reginfo')
    start = lines.index('Local Bus Controller Registers')

    # Each of the eight chip selects has a base register and an option register
    for seq in range(8):
        mat = re.match(rf'^BR{seq}\t0x([0-9A-F]{{8}})\tOR{seq}\t0x([0-9A-F]{{8}})$',
                       lines[start + 1 + seq])
        assert mat, f'bad line {lines[start + 1 + seq]}'
    assert re.match(r'^LBCR\t0x[0-9A-F]{8}\tLCRR\t0x[0-9A-F]{8}$',
                    lines[start + 9])


@pytest.mark.buildconfigspec('cmd_reginfo')
@pytest.mark.buildconfigspec('mpc85xx')
@pytest.mark.buildconfigspec('cmd_addrmap')
def test_reginfo_addrmap(ubman):
    """Check that reginfo agrees with the address map

    Every mapping the addrmap command lists is set up through a TLB entry, so
    it must appear among the valid entries reginfo shows, with the same
    physical address and size.
    """
    entries = get_tlb_entries(ubman)
    valid = [entry[1:] for entry in entries if entry[0]]

    lines = get_lines(ubman, 'addrmap')
    assert lines[0].split() == ['vaddr', 'paddr', 'size']

    count = 0
    for line in lines[2:]:
        vaddr, paddr, size = (int(item, 16) for item in line.split())
        assert (vaddr, paddr, size) in valid, f'no TLB entry for {line}'
        count += 1

    # The board maps at least its own memory
    assert count
