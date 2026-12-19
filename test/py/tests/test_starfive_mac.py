# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the StarFive VisionFive 2 mac command

The command reads and writes the board-identity EEPROM over I2C, which
neither sandbox nor any QEMU board which CI runs has, so the tests run on the
VisionFive 2 board in the lab. Only the read-only forms are used: the bare
command and 'mac raw' show the copy of the EEPROM which U-Boot reads at
start-up and 'mac read_eeprom' reads the device again. The sub-commands which
change that copy are used only with a value they refuse, which stores
nothing, and 'mac write_eeprom' is left alone, since between them they would
rewrite the board's identity.
"""

import re
import pytest

# Size of struct starfive_eeprom: a 12-byte header, a 96-byte vendor atom and
# a 28-byte custom atom
EEPROM_LEN = 136

# Signature at the start of the header, for 'StarFive VisionFive'
SIGNATURE = 'SFVF'

# Line which brackets the listing the bare command shows
BANNER = '--------EEPROM INFO--------'

# First line of the usage message, from the command's short help
USAGE = 'mac - display and program the board revision and MAC address in EEPROM'

# A MAC address as the listing prints it
MAC_RE = r'[0-9a-f]{2}(?::[0-9a-f]{2}){5}'

# StarFive's OUI, which both MAC addresses must start with
OUI = '6C:CF:39:'

# Values which the sub-commands that check them refuse, with what each
# reports. None of these stores anything, so the board's identity is safe:
# the MAC address is outside the OUI, the PCB revision is read as hex and so
# is 256, and the BOM revision is not an uppercase letter
REFUSED = [
    ('mac0_address 00:11:22:33:44:55',
     f"The MAC address doesn't match StarFive OUI {OUI}"),
    ('mac1_address 00:11:22:33:44:55',
     f"The MAC address doesn't match StarFive OUI {OUI}"),
    ('pcb_revision 100', 'PCB revision must not be greater than 255'),
    ('bom_revision a',
     'BOM revision must be an uppercase letter between A and Z'),
]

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

def check_dump(lines):
    """Check the form of a hex dump of the memory copy

    Args:
        lines: list of str: the dump's lines

    Returns:
        str: the bytes of the dump, as hex characters
    """
    assert len(lines) == (EEPROM_LEN + 15) // 16
    data = ''
    for i, line in enumerate(lines):
        mat = re.fullmatch(r'([0-9A-F]{2}): ([0-9A-F ]+)', line)
        assert mat, f'malformed dump line {line!r}'
        assert int(mat.group(1), 16) == i * 16

        vals = mat.group(2).split()
        assert len(vals) == min(16, EEPROM_LEN - i * 16)
        data += ''.join(vals)

    return data

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
def test_mac_cmd(ubman):
    """Check the listing the bare command shows

    The vendor, the serial number, the revisions and the two MAC addresses are
    the board's own, so check the form of each line rather than its value. The
    fields shown depend on the version of the custom atom, so follow that.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'mac')
    assert ubman.run_command('echo $?') == '0'

    assert lines[0] == BANNER
    assert lines[-1] == BANNER
    body = lines[1:-1]

    assert re.fullmatch(r'Vendor : \S.*', body[0])
    assert re.fullmatch(r'Product full SN: \S.*', body[1])

    mat = re.fullmatch(r'data version: 0x([0-9a-f]+)', body[2])
    assert mat, f'malformed version line {body[2]!r}'
    version = int(mat.group(1), 16)

    if version in [2, 3]:
        assert re.fullmatch(r'PCB revision: 0x[0-9a-f]+', body[3])
        assert re.fullmatch(r'BOM revision: [A-Z]', body[4])
        assert re.fullmatch(f'Ethernet MAC0 address: {MAC_RE}', body[5])
        assert re.fullmatch(f'Ethernet MAC1 address: {MAC_RE}', body[6])

        # Version 3 adds the on-board module flag, named only when it is set
        if version == 3:
            assert re.fullmatch(r'Onboard module:(?: WIFI/BT)?', body[7])
            assert len(body) == 8
        else:
            assert len(body) == 7
    else:
        # Any other version is reported and the copy shown as a hex dump
        assert body[3] == f'Custom data v{version} is not Supported'
        check_dump(body[4:])

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
def test_mac_raw_cmd(ubman):
    """Check the hex dump of the memory copy

    The contents are the board's own, so check the form of the dump and the
    signature which U-Boot looks for at the start of the header.

    Args:
        ubman: U-Boot console
    """
    data = check_dump(get_lines(ubman, 'mac raw'))
    assert ubman.run_command('echo $?') == '0'

    assert bytes.fromhex(data[:2 * len(SIGNATURE)]).decode() == SIGNATURE

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
def test_mac_read_eeprom_cmd(ubman):
    """Check that the EEPROM can be read again

    The command says nothing when it succeeds, so compare the memory copy
    before and after: reading the same device twice must give the same bytes.

    Args:
        ubman: U-Boot console
    """
    before = check_dump(get_lines(ubman, 'mac raw'))

    assert get_lines(ubman, 'mac read_eeprom') == []
    assert ubman.run_command('echo $?') == '0'

    assert check_dump(get_lines(ubman, 'mac raw')) == before

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
@pytest.mark.buildconfigspec('cmd_err_msg')
def test_mac_refused_cmd(ubman):
    """Check that a value a sub-command refuses is reported as a failure

    Each of these sub-commands stores nothing when it refuses the value, so
    the memory copy is the same afterwards and the board's identity is left
    alone. The EEPROM itself is only written by 'mac write_eeprom', which
    these tests never run.

    Args:
        ubman: U-Boot console
    """
    before = check_dump(get_lines(ubman, 'mac raw'))

    for sub, msg in REFUSED:
        lines = get_lines(ubman, f'mac {sub}')
        assert lines == [msg], f"'mac {sub}' shows {lines}"
        assert ubman.run_command('echo $?') == '1'

    assert check_dump(get_lines(ubman, 'mac raw')) == before

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_mac_stray_arg_cmd(ubman):
    """Check that an argument after a sub-command which takes none is refused

    Only 'mac raw' is used here, since the other three either read the device
    or change the memory copy.

    Args:
        ubman: U-Boot console
    """
    lines = get_lines(ubman, 'mac raw extra')
    assert lines[0] == USAGE
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('target_starfive_visionfive2')
@pytest.mark.buildconfigspec('id_eeprom')
def test_mac_usage_cmd(ubman):
    """Check that a sub-command the command does not have shows the usage

    An option is refused the same way, since the command has none.

    Args:
        ubman: U-Boot console
    """
    for cmd in ['mac badsub', 'mac -x']:
        lines = get_lines(ubman, cmd)
        assert lines[0] == USAGE, f"'{cmd}' shows {lines[0]!r}"
        assert ubman.run_command('echo $?') == '1'
