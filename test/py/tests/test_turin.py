# SPDX-License-Identifier: GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

"""Tests for the AMD EPYC Turin bring-up commands (fch, mca and smn)

Only gigabyte_mz33_ar1 and gigabyte_mz33_ar1_opensil set CONFIG_ARCH_AMD_TURIN,
so these tests run on that board in the lab and skip everywhere else. The
tests are all read-only: none of them writes an SMN register, a
power-management register or a machine-check bank, so they leave the board as
they found it.

They are in Python because neither of those two builds can carry
CONFIG_UNIT_TEST: the PSP starts a 1MB image and the unit tests make it 1.3MB,
so test/cmd/turin.c is never built.
"""

import re

import pytest

# 'fch irq' has one line per interrupt source, 0x00 to 0x7f
FCH_IRQ_ROUTES = 0x80

# A routing line: the index, then the PIC-mode and I/O APIC-mode IRQs
RE_IRQ = re.compile(r'^ {3}([0-9a-f]{2}) {3}([0-9a-f]{2}) {4}([0-9a-f]{2})$')

# 'fch pm' dumps 0x100 bytes of registers as 32-bit words, four to a line
FCH_PM_ADDR = 0xfed80300
FCH_PM_LINES = 0x100 // 4 // 4

# A print_buffer() line: the address, four words and the ASCII column
RE_DUMP = re.compile(r'^([0-9a-f]{8}): ([0-9a-f]{8} ){3}[0-9a-f]{8} {2}.{16}$')

# 'mca' reports how many banks the processor has before listing any of them
RE_BANKS = re.compile(r'^(\d+) banks$')

# The first and second line of a bank's report
RE_BANK = re.compile(r'^bank +(\d+): ipid ([0-9a-f]{16}) status ([0-9a-f]{16})'
                     r' addr ([0-9a-f]{16})$')
RE_BANK2 = re.compile(r'^ +misc ([0-9a-f]{16}) synd ([0-9a-f]{16})'
                      r' config ([0-9a-f]{16})$')

# The data fabric's ECAM window registers, as seen on SMN. U-Boot points the
# window at CONFIG_PCIE_ECAM_BASE and sets the enable bit in the low word
SMN_DF_MMCONF = 0x49000c10
SMN_DF_MMCONF_EN = 1

# A line of 'smn md' output: the address and up to four words
RE_SMN = re.compile(r'^([0-9a-f]{8}): ([0-9a-f]{8})( [0-9a-f]{8})*$')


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


def irq_lines(ubman, cmd):
    """Run an 'fch irq' command and return its routing lines

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): command to run

    Returns:
        list of str: the lines after the header
    """
    lines = get_lines(ubman, cmd)
    assert lines[0] == 'Index  PIC  APIC'
    for line in lines[1:]:
        assert RE_IRQ.match(line), f'bad routing line {line!r}'

    return lines[1:]


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_fch_irq(ubman):
    """Check that 'fch irq' lists the interrupt routing"""
    routed = irq_lines(ubman, 'fch irq')

    # -a shows every source, routed or not
    every = irq_lines(ubman, 'fch irq -a')
    assert len(every) == FCH_IRQ_ROUTES
    assert [int(RE_IRQ.match(line).group(1), 16)
            for line in every] == list(range(FCH_IRQ_ROUTES))

    # without it the unrouted sources are left out, so this is a subset
    assert set(routed).issubset(set(every))
    assert len(routed) < FCH_IRQ_ROUTES


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_fch_pm(ubman):
    """Check that 'fch pm' dumps the power-management registers"""
    lines = get_lines(ubman, 'fch pm')
    assert len(lines) == FCH_PM_LINES
    for i, line in enumerate(lines):
        match = RE_DUMP.match(line)
        assert match, f'bad dump line {line!r}'
        assert int(match.group(1), 16) == FCH_PM_ADDR + i * 0x10


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_fch_usage(ubman):
    """Check that fch shows its usage message for a bad sub-command"""
    for cmd in ['fch', 'fch bad', 'fch irq -a bad']:
        out = ubman.run_command(cmd)
        assert 'Usage:' in out
        assert 'show the interrupt routing' in out


@pytest.mark.buildconfigspec('arch_amd_turin')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_turin_fch_stray(ubman):
    """Check that fch refuses an argument it would otherwise ignore

    Only CONFIG_CMD_ARG_CHECK builds these checks, which is what the second
    buildconfigspec asks for.
    """
    for cmd in ['fch irq bad', 'fch pm bad']:
        out = ubman.run_command(cmd)
        assert 'Usage:' in out
        assert 'show the interrupt routing' in out


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_mca(ubman):
    """Check that 'mca' reports the machine-check banks"""
    lines = get_lines(ubman, 'mca all')
    match = RE_BANKS.match(lines[0])
    assert match, f'bad bank count {lines[0]!r}'
    banks = int(match.group(1))
    assert banks

    # 'all' reports every bank, two lines each
    assert len(lines) == 1 + 2 * banks
    for bank in range(banks):
        first = RE_BANK.match(lines[1 + bank * 2])
        assert first, f'bad bank line {lines[1 + bank * 2]!r}'
        assert int(first.group(1)) == bank
        assert RE_BANK2.match(lines[2 + bank * 2]), \
            f'bad bank line {lines[2 + bank * 2]!r}'

    # without it only the banks holding an error are reported
    plain = get_lines(ubman, 'mca')
    assert plain[0] == lines[0]
    assert set(plain).issubset(set(lines))


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_mca_usage(ubman):
    """Check that mca shows its usage message for too many arguments"""
    out = ubman.run_command('mca all clear')
    assert 'Usage:' in out
    assert 'show banks with a valid error' in out


@pytest.mark.buildconfigspec('arch_amd_turin')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_turin_mca_stray(ubman):
    """Check that mca refuses an argument it would otherwise ignore

    Only CONFIG_CMD_ARG_CHECK builds this check, which is what the second
    buildconfigspec asks for.
    """
    out = ubman.run_command('mca bad')
    assert 'Usage:' in out
    assert 'show banks with a valid error' in out


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_smn(ubman):
    """Check that 'smn md' reads the SMN registers U-Boot has set up"""
    ecam = int(ubman.config.buildconfig.get('config_pcie_ecam_base'), 16)

    # the data fabric's ECAM-window registers, which U-Boot points at the ECAM
    lines = get_lines(ubman, f'smn md {SMN_DF_MMCONF:x} 4')
    assert len(lines) == 1
    match = RE_SMN.match(lines[0])
    assert match, f'bad SMN line {lines[0]!r}'
    assert int(match.group(1), 16) == SMN_DF_MMCONF
    assert int(match.group(2), 16) == (ecam | SMN_DF_MMCONF_EN)

    # a fifth word starts a new line, with its own address
    lines = get_lines(ubman, f'smn md {SMN_DF_MMCONF:x} 5')
    assert len(lines) == 2
    match = RE_SMN.match(lines[1])
    assert match, f'bad SMN line {lines[1]!r}'
    assert int(match.group(1), 16) == SMN_DF_MMCONF + 0x10

    # a single word is the default
    lines = get_lines(ubman, f'smn md {SMN_DF_MMCONF:x}')
    assert lines == [f'{SMN_DF_MMCONF:08x}: {ecam | SMN_DF_MMCONF_EN:08x}']


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_smn_usage(ubman):
    """Check that smn shows its usage message when an argument is missing"""
    for cmd in ['smn', 'smn md', f'smn bad {SMN_DF_MMCONF:x}',
                f'smn mw {SMN_DF_MMCONF:x}']:
        out = ubman.run_command(cmd)
        assert 'Usage:' in out
        assert 'words from SMN address' in out
