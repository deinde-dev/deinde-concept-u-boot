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

# A source which is unrouted reads as 0x1f, or as 0 if it was never set
IRQ_UNROUTED = (0x00, 0x1f)

# The board's routing table, which turin_irq_routing_init() writes to the FCH
FCH_IRQ_NODE = '/fch'
FCH_IRQ_PROP = 'amd,irq-routing'

# The property as the fdt command prints it, as <index pic apic> triples
RE_FDT_CELLS = re.compile(FCH_IRQ_PROP + r' = <((?:0x[0-9a-f]{8} ?)+)>$')

# 'fch pm' dumps 0x100 bytes of registers as 32-bit words, four to a line
FCH_PM_ADDR = 0xfed80300
FCH_PM_WORDS = 0x100 // 4
FCH_PM_LINES = FCH_PM_WORDS // 4

# A print_buffer() line: the address, four words and the ASCII column
RE_DUMP = re.compile(r'^([0-9a-f]{8}): ((?:[0-9a-f]{8} ){3}[0-9a-f]{8})'
                     r' {2}.{16}$')

# The PCI control register, in which U-Boot asks for PIC interrupts to go out
# as messages rather than as PIC or NMI message types
PM_PCI_CTRL = 0x08
PM_MSG_INTR_EN = 1 << 4
PM_PIC_MSG_SEL = 1 << 5
PM_NMI_MSG_SEL = 1 << 6

# The interrupt virtual-wire register, which U-Boot writes in full
PM_PCI_INT_VW = 0xa8
PM_PCI_INT_VW_MODE = 0x80ffcef8

# 'mca' reports how many banks the processor has before listing any of them
RE_BANKS = re.compile(r'^(\d+) banks$')

# The first and second line of a bank's report
RE_BANK = re.compile(r'^bank +(\d+): ipid ([0-9a-f]{16}) status ([0-9a-f]{16})'
                     r' addr ([0-9a-f]{16})$')
RE_BANK2 = re.compile(r'^ +misc ([0-9a-f]{16}) synd ([0-9a-f]{16})'
                      r' config ([0-9a-f]{16})$')

# MCA_IPID says what hardware is behind a bank: its type in bits 63:48 and its
# hardware ID in bits 43:32
MCA_IPID_TYPE_SHIFT = 48
MCA_IPID_HWID_SHIFT = 32
MCA_IPID_HWID_MASK = 0xfff

# Banks 0 to 3 belong to the core itself, with the type in bank order, and
# bank 4 is reserved and reads as zero
MCA_HWID_CORE = 0x0b0
MCA_CORE_BANKS = 4
MCA_RESERVED_BANK = 4

# A bank only holds an error when its status register has the valid bit set
MCA_STATUS_VAL = 1 << 63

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


def is_routed(line):
    """Work out whether a routing line is routed in either mode

    Args:
        line (str): routing line, as matched by RE_IRQ

    Returns:
        bool: True if the source has an IRQ in PIC or in I/O APIC mode
    """
    pic, apic = (int(val, 16) for val in RE_IRQ.match(line).group(2, 3))

    return pic not in IRQ_UNROUTED or apic not in IRQ_UNROUTED


def irq_routes(ubman, cmd):
    """Run an 'fch irq' command and return the routing it reports

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): command to run

    Returns:
        dict: key is the source index, value is a tuple of the PIC-mode and
            I/O APIC-mode IRQs
    """
    routes = {}
    for line in irq_lines(ubman, cmd):
        index, pic, apic = (int(val, 16)
                            for val in RE_IRQ.match(line).groups())
        routes[index] = (pic, apic)

    return routes


def pm_words(ubman, cmd):
    """Run a command which dumps the power-management registers

    This checks the form of the dump, then returns the registers themselves.

    Args:
        ubman (ConsoleBase): U-Boot console
        cmd (str): command to run

    Returns:
        list of int: the 32-bit words of the dump, in address order
    """
    lines = get_lines(ubman, cmd)
    assert len(lines) == FCH_PM_LINES
    words = []
    for i, line in enumerate(lines):
        match = RE_DUMP.match(line)
        assert match, f'bad dump line {line!r}'
        assert int(match.group(1), 16) == FCH_PM_ADDR + i * 0x10
        words += [int(word, 16) for word in match.group(2).split()]

    return words


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_fch_irq(ubman):
    """Check that 'fch irq' lists the interrupt routing"""
    routed = irq_lines(ubman, 'fch irq')

    # -a shows every source, routed or not
    every = irq_lines(ubman, 'fch irq -a')
    assert len(every) == FCH_IRQ_ROUTES
    assert [int(RE_IRQ.match(line).group(1), 16)
            for line in every] == list(range(FCH_IRQ_ROUTES))

    # without it the sources which are unrouted in both modes are left out,
    # and nothing else differs
    assert routed == [line for line in every if is_routed(line)]
    assert len(routed) < FCH_IRQ_ROUTES


@pytest.mark.buildconfigspec('arch_amd_turin')
@pytest.mark.buildconfigspec('cmd_fdt')
def test_turin_fch_irq_dt(ubman):
    """Check 'fch irq' against the routing table U-Boot wrote

    turin_irq_routing_init() writes the board's amd,irq-routing table to the
    FCH's index/data registers at boot, so every entry in it must read back
    exactly. The table is read from the control devicetree rather than written
    out here, since each board has its own.
    """
    routes = irq_routes(ubman, 'fch irq -a')

    ubman.run_command('fdt addr $fdtcontroladdr')
    lines = get_lines(ubman, f'fdt print {FCH_IRQ_NODE} {FCH_IRQ_PROP}')
    assert len(lines) == 1
    match = RE_FDT_CELLS.match(lines[0])
    assert match, f'bad routing property {lines[0]!r}'

    cells = [int(cell, 16) for cell in match.group(1).split()]
    assert cells and not len(cells) % 3
    for index, pic, apic in zip(cells[::3], cells[1::3], cells[2::3]):
        assert routes[index] == (pic, apic), \
            f'source {index:#04x} reads back {routes[index]}'


@pytest.mark.buildconfigspec('arch_amd_turin')
def test_turin_fch_pm(ubman):
    """Check that 'fch pm' dumps the power-management registers"""
    pm_words(ubman, 'fch pm')


@pytest.mark.buildconfigspec('arch_amd_turin')
@pytest.mark.buildconfigspec('cmd_memory')
def test_turin_fch_pm_values(ubman):
    """Check 'fch pm' against md.l and the registers U-Boot sets

    The command dumps the same block of memory as 'md.l', so the two must
    agree word for word. turin_irq_routing_init() then sets how the FCH
    delivers interrupts, in the PCI control and interrupt virtual-wire
    registers, so check what it left there.
    """
    words = pm_words(ubman, 'fch pm')
    assert words == pm_words(ubman, f'md.l {FCH_PM_ADDR:x} {FCH_PM_WORDS:x}')

    # PIC interrupts go out as messages, and as neither of the other types
    ctrl = words[PM_PCI_CTRL // 4]
    assert ctrl & PM_MSG_INTR_EN
    assert not ctrl & (PM_PIC_MSG_SEL | PM_NMI_MSG_SEL)

    # PCI interrupts go out as virtual wires, in the mode U-Boot writes
    assert words[PM_PCI_INT_VW // 4] == PM_PCI_INT_VW_MODE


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
    """Check that 'mca' reports the machine-check banks

    The bank layout is fixed by the hardware, so the IPIDs are checked as
    well as the form of the report. The status registers hold whatever the
    last boot left behind, so those are only read, never expected.
    """
    lines = get_lines(ubman, 'mca all')
    match = RE_BANKS.match(lines[0])
    assert match, f'bad bank count {lines[0]!r}'
    banks = int(match.group(1))
    assert banks > MCA_RESERVED_BANK

    # 'all' reports every bank, two lines each
    assert len(lines) == 1 + 2 * banks
    ipid = {}
    status = {}
    zeros = {}
    for bank in range(banks):
        first = RE_BANK.match(lines[1 + bank * 2])
        assert first, f'bad bank line {lines[1 + bank * 2]!r}'
        second = RE_BANK2.match(lines[2 + bank * 2])
        assert second, f'bad bank line {lines[2 + bank * 2]!r}'
        assert int(first.group(1)) == bank
        ipid[bank] = int(first.group(2), 16)
        status[bank] = int(first.group(3), 16)
        zeros[bank] = not any(int(val, 16) for val
                              in first.group(2, 3, 4) + second.groups())

    # banks 0 to 3 are the core's own, in type order
    for bank in range(MCA_CORE_BANKS):
        hwid = (ipid[bank] >> MCA_IPID_HWID_SHIFT) & MCA_IPID_HWID_MASK
        assert hwid == MCA_HWID_CORE, \
            f'bank {bank} has hardware ID {hwid:#05x}'
        assert ipid[bank] >> MCA_IPID_TYPE_SHIFT == bank

    # the bank after them is reserved, so every register of it reads as zero
    assert zeros[MCA_RESERVED_BANK]

    # without 'all' exactly the banks whose status is valid are reported
    expect = [lines[0]]
    for bank in range(banks):
        if status[bank] & MCA_STATUS_VAL:
            expect += lines[1 + bank * 2:3 + bank * 2]
    assert get_lines(ubman, 'mca') == expect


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
