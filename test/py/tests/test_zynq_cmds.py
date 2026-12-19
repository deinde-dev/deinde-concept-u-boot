# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the zynq and zynqmp commands

Neither sandbox nor any QEMU board which CI runs carries these commands, so
the tests run on the Xilinx Zynq and Zynq UltraScale+ boards in the lab. Only
read-only sub-commands are used, so nothing the tests do survives a reset.
"""

import re
import pytest

@pytest.mark.buildconfigspec('cmd_zynq')
def test_zynq_cmd_usage(ubman):
    """Check that the zynq command shows its usage message

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynq')
    assert 'zynq - Zynq specific commands' in output
    assert 'Usage:' in output
    assert ubman.run_command('echo $?') == '1'

    output = ubman.run_command('zynq nosuchthing')
    assert 'zynq - Zynq specific commands' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynq_rsa')
def test_zynq_cmd_rsa_args(ubman):
    """Check that 'zynq rsa' without an address shows the usage message

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynq rsa')
    assert 'rsa <baseaddr>' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynq_aes')
def test_zynq_cmd_aes_args(ubman):
    """Check that 'zynq aes' refuses a count between its two forms

    The command takes either 'aes load|loadp src len' or
    'aes src srclen dst dstlen', so three arguments is too few either way.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynq aes 100')
    assert 'aes <srcaddr> <srclen> <dstaddr> <dstlen>' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynq_rsa')
def test_zynq_cmd_rsa_bad_args(ubman):
    """Check the argument checks of the rsa sub-command

    The sub-command refuses an address which is not a hex number before it
    looks at the image, so neither form reaches the boot image or the
    eFUSE.

    Args:
        ubman -- U-Boot console
    """
    for cmd in ('zynq rsa xyz', 'zynq rsa 100x'):
        output = ubman.run_command(cmd)
        assert 'zynq - Zynq specific commands' in output, cmd
        assert ubman.run_command('echo $?') == '1', cmd

@pytest.mark.buildconfigspec('cmd_zynq_aes')
def test_zynq_cmd_aes_bad_args(ubman):
    """Check the argument checks of the aes sub-command

    The sub-command takes either an operation and two arguments or four
    addresses, and reads each one as a hex number. Every case here stops at
    one of those checks, so none of them starts the AES engine.

    Args:
        ubman -- U-Boot console
    """
    for cmd in ('zynq aes 100 200', 'zynq aes load 100',
                'zynq aes 100 200 300', 'zynq aes 100 200 300 400 500',
                'zynq aes load xyz 200', 'zynq aes loadp 100 xyz',
                'zynq aes xyz 200 300 400', 'zynq aes 100 200 300 xyz'):
        output = ubman.run_command(cmd)
        assert 'zynq - Zynq specific commands' in output, cmd
        assert ubman.run_command('echo $?') == '1', cmd

@pytest.mark.buildconfigspec('cmd_zynq_rsa')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_zynq_cmd_stray_arg(ubman):
    """Check that the rsa sub-command refuses an argument it would ignore

    It reads one address and nothing else, and the dispatcher compares the
    count against the sub-command's table entry, so a second word is
    refused rather than ignored. The refusal comes before the image is
    looked at, so this reaches no hardware either.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynq rsa 100 200')
    assert 'zynq - Zynq specific commands' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_usage(ubman):
    """Check that the zynqmp command shows its usage message

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp')
    assert 'zynqmp - ZynqMP sub-system' in output
    assert 'zynqmp mmio_read address' in output
    assert ubman.run_command('echo $?') == '1'

    output = ubman.run_command('zynqmp nosuchthing')
    assert 'zynqmp - ZynqMP sub-system' in output
    assert ubman.run_command('echo $?') == '1'

    output = ubman.run_command('zynqmp mmio_read')
    assert 'zynqmp - ZynqMP sub-system' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_mmio_read(ubman):
    """Read a register which the board code itself reads on every boot

    The CSU multi-boot register is at a fixed address on every ZynqMP part
    and multi_boot() in board/xilinx/zynqmp/zynqmp.c reads it through the
    same firmware call, so the PMU firmware is known to allow it. Its value
    differs from board to board, so check only the form of the line.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp mmio_read ffca0010')
    assert re.match('^mmio read value at 0xffca0010 = 0x[0-9a-f]+$', output)
    assert ubman.run_command('echo $?') == '0'

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_subcmd_args(ubman):
    """Check that each sub-command refuses a bad argument count

    Each of these counts its arguments before it asks the
    platform-management unit for anything, so none of them reaches the
    hardware. The dispatcher turns the usage error into the whole command's
    usage message, as it does for a sub-command it does not know.

    Args:
        ubman -- U-Boot console
    """
    for cmd in ('zynqmp secure 100', 'zynqmp mmio_write 100 200',
                'zynqmp pmufw 100', 'zynqmp rsa 100 200', 'zynqmp sha3 100',
                'zynqmp reboot'):
        output = ubman.run_command(cmd)
        assert 'zynqmp - ZynqMP sub-system' in output, cmd
        assert ubman.run_command('echo $?') == '1', cmd

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_aes_args(ubman):
    """Check that 'zynqmp aes' with too few arguments is refused

    This sub-command asks for the firmware version before it looks at its
    arguments, so on PMU firmware v1.0 or older it reports that the feature
    needs a newer firmware rather than showing the usage message. Either way
    it refuses the command, so accept both.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp aes 100')
    assert ('zynqmp - ZynqMP sub-system' in output or
            'ERR: PMUFW v1.0 or less is detected' in output)
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynqmp')
@pytest.mark.buildconfigspec('define_tcm_ocm_mmap')
def test_zynqmp_cmd_tcminit_args(ubman):
    """Check that 'zynqmp tcminit' refuses a mode it does not know

    The sub-command compares the mode against the names and numbers it
    accepts before it disables the cache, so a mode it rejects leaves the
    tightly-coupled memory alone.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp tcminit nosuchmode')
    assert 'Mode should be either lockstep/split' in output
    assert ubman.run_command('echo $?') == '1'

    output = ubman.run_command('zynqmp tcminit')
    assert 'zynqmp - ZynqMP sub-system' in output
    assert ubman.run_command('echo $?') == '1'

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_mmio_read_status(ubman):
    """Read the CSU status register and check it against verify_auth

    Bit 0 of that register says whether the boot image was authenticated,
    which is what the verify_auth sub-command records in boot_auth, so the
    two sub-commands can be checked against each other. print_secure_boot()
    reads the same register on every boot, through the same firmware call,
    so the PMU firmware is known to allow it.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp mmio_read ffca0000')
    match = re.match('^mmio read value at 0xffca0000 = 0x([0-9a-f]+)$', output)
    assert match
    assert ubman.run_command('echo $?') == '0'

    ubman.run_command('zynqmp verify_auth')
    assert ubman.run_command('echo $boot_auth') == \
        str(int(match.group(1), 16) & 1)

@pytest.mark.buildconfigspec('cmd_zynqmp')
def test_zynqmp_cmd_verify_auth(ubman):
    """Check that 'zynqmp verify_auth' reports the boot authentication state

    The sub-command reads the CSU status register, which print_secure_boot()
    reads at boot as well, and records the result in the boot_auth
    environment variable, which it leaves set.

    Args:
        ubman -- U-Boot console
    """
    ubman.run_command('zynqmp verify_auth')
    assert ubman.run_command('echo $?') == '0'
    assert ubman.run_command('echo $boot_auth') in ('0', '1')

@pytest.mark.buildconfigspec('cmd_zynqmp')
@pytest.mark.buildconfigspec('cmd_arg_check')
def test_zynqmp_cmd_stray_arg(ubman):
    """Check that a sub-command refuses an argument it would ignore

    The verify_auth sub-command takes no arguments of its own and the
    dispatcher compares the count against the sub-command's table entry, so
    an extra word is refused rather than ignored.

    Args:
        ubman -- U-Boot console
    """
    output = ubman.run_command('zynqmp verify_auth 1')
    assert 'zynqmp - ZynqMP sub-system' in output
    assert ubman.run_command('echo $?') == '1'
