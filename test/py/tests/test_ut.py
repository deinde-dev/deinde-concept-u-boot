# SPDX-License-Identifier: GPL-2.0
"""
Unit-test runner

Provides a test_ut() function which is used by conftest.py to run each unit
test one at a time, as well setting up some files needed by the tests.

# Copyright (c) 2016, NVIDIA CORPORATION. All rights reserved.
"""
import collections
import gzip
import hashlib
import os
import os.path
import re
import filelock
import pytest

import utils
# pylint: disable=E0611
from fs_helper import DiskHelper, FsHelper
from test_android import test_abootimg
from img.vbe import setup_vbe_image
from img.common import mkdir_cond, copy_partition, setup_extlinux_image
from img.fedora import setup_fedora_image
from img.ubuntu import setup_ubuntu_image
from img.armbian import setup_bootmenu_image
from img.bls import setup_bls_image
from img.chromeos import setup_cros_image
from img.android import setup_android_image
from img.efi import setup_efi_image
from img.cedit import setup_cedit_file
from img.localboot import setup_localboot_image
from img.rauc import setup_rauc_image

# Set once this process has set up the disk images used by the bootstd tests
bootstd_images_done = False


def setup_dm_images(config, log):
    """Create the images used by the driver-model tests

    Args:
        config (ArbitraryAttributeContainer): Configuration
        log (multiplexed_log.Logfile): Log to write to
    """

    # This is used by flash-stick@0 in test.py
    fn = config.persistent_data_dir + '/testflash.bin'
    if not os.path.exists(fn):
        data = b'this is a test'
        data += b'\x00' * ((4 * 1024 * 1024) - len(data))
        with open(fn, 'wb') as fh:
            fh.write(data)

    fn = config.persistent_data_dir + '/spi.bin'
    if not os.path.exists(fn):
        data = b'\x00' * (2 * 1024 * 1024)
        with open(fn, 'wb') as fh:
            fh.write(data)

    # Create a file with a single partition (used by /scsi in test.dts) */
    fn = config.persistent_data_dir + '/scsi.img'
    if not os.path.exists(fn):
        data = b'\x00' * (2 * 1024 * 1024)
        with open(fn, 'wb') as fh:
            fh.write(data)
        utils.run_and_log_no_ubman(log, f'sfdisk {fn}', stdin=b'type=83')

    # These two are used by test/dm/host.c
    FsHelper(config, 'ext2', 2, '2MB').mk_fs()
    FsHelper(config, 'fat32', 1, '1MB').mk_fs()

    # This is used by test/cmd/mbr.c
    mmc_dev = 6
    fn = os.path.join(config.persistent_data_dir, f'mmc{mmc_dev}.img')
    data = b'\x00' * (12 * 1024 * 1024)
    with open(fn, 'wb') as fh:
        fh.write(data)

    # This is used by test/cmd/unzip.c
    mmc_dev = 19
    fn = os.path.join(config.persistent_data_dir, f'mmc{mmc_dev}.img')
    data = b'\x00' * (32 * 1024 * 1024)
    with open(fn, 'wb') as fh:
        fh.write(data)


@pytest.mark.buildconfigspec('ut_dm')
def test_ut_dm_init(ubman):
    """Initialize data for ut dm tests."""
    setup_dm_images(ubman.config, ubman.log)


def setup_bootstd_images(u_boot_config, u_boot_log):
    """Create the disk images used by the bootstd tests

    Args:
        u_boot_config (ArbitraryAttributeContainer): Configuration
        u_boot_log (multiplexed_log.Logfile): Log to write to
    """
    # Create the images for the driver-model tests too, so that this one
    # test is enough to run all the unit tests by hand afterwards
    setup_dm_images(u_boot_config, u_boot_log)

    setup_fedora_image(u_boot_config, u_boot_log, 1, 'mmc')
    setup_bls_image(u_boot_config, u_boot_log, 15, 'mmc')
    setup_bootmenu_image(u_boot_config, u_boot_log)
    setup_cedit_file(u_boot_config, u_boot_log)
    setup_cros_image(u_boot_config, u_boot_log)
    setup_android_image(u_boot_config, u_boot_log)
    setup_efi_image(u_boot_config)
    setup_rauc_image(u_boot_config, u_boot_log, 16)
    setup_rauc_image(u_boot_config, u_boot_log, 18,
                     ('boot_a', 'root_a', 'boot_b', 'root_b'))
    setup_ubuntu_image(u_boot_config, u_boot_log, 3, 'flash', '25.04')
    setup_localboot_image(u_boot_config, u_boot_log)
    setup_vbe_image(u_boot_config, u_boot_log)

    # Generate TKey emulator disk key for LUKS encryption
    # The emulator generates pubkey as 0x50 + (i & 0xf) for i in range(32)
    # Disk key = SHA256(hex_string_of_pubkey), matching tkey_derive_disk_key()
    # Allow override via external key file for testing with real keys
    override_keyfile = os.path.join(u_boot_config.source_dir, 'override.bin')
    if os.path.exists(override_keyfile):
        keyfile = override_keyfile
        u_boot_log.action(f'Using override TKey key: {keyfile}')
    else:
        pubkey = bytes([0x50 + (i & 0xf) for i in range(32)])
        disk_key = hashlib.sha256(pubkey.hex().encode()).digest()
        keyfile = os.path.join(u_boot_config.persistent_data_dir, 'tkey_emul.key')
        with open(keyfile, 'wb') as f:
            f.write(disk_key)
        u_boot_log.action(f'Generated TKey emulator disk key: {keyfile}')

    setup_ubuntu_image(u_boot_config, u_boot_log, 11, 'mmc', use_fde=1)
    setup_ubuntu_image(u_boot_config, u_boot_log, 12, 'mmc', use_fde=2,
                       luks_kdf='argon2id')
    setup_ubuntu_image(u_boot_config, u_boot_log, 13, 'mmc', use_fde=2,
                       luks_kdf='argon2id', encrypt_keyfile=keyfile)

    # Create mmc14 with a known master key for pre_derived unlock testing
    # For LUKS2 with aes-xts-plain64, we need a 64-byte (512-bit) master key
    master_key = bytes([0x20 + (i & 0x3f) for i in range(64)])
    master_keyfile = os.path.join(u_boot_config.persistent_data_dir,
                                  'luks_master.key')
    with open(master_keyfile, 'wb') as f:
        f.write(master_key)
    u_boot_log.action(f'Generated LUKS master key: {master_keyfile}')
    setup_ubuntu_image(u_boot_config, u_boot_log, 14, 'mmc', use_fde=2,
                       luks_kdf='argon2id', encrypt_keyfile=keyfile,
                       master_keyfile=master_keyfile)

def ensure_bootstd_images(config, log, required):
    """Create the disk images used by the bootstd tests, once per run

    Parallel workers share the image files: the first one creates them and
    the others wait for it, so that no worker overwrites images that another
    one is using.

    Args:
        config (ArbitraryAttributeContainer): Configuration
        log (multiplexed_log.Logfile): Log to write to
        required (bool): True to raise an exception if the images cannot be
            created, False to only log it

    Return:
        bool: True if this call created the images
    """
    global bootstd_images_done

    created = False
    if bootstd_images_done:
        return created
    try:
        if not os.environ.get('PYTEST_XDIST_WORKER'):
            setup_bootstd_images(config, log)
            created = True
        else:
            # conftest.py removes the done file when a parallel run starts
            build_dir = config.build_dir
            done = os.path.join(build_dir, 'bootstd-images.done')
            with filelock.FileLock(os.path.join(build_dir,
                                                'bootstd-images.lock')):
                if not os.path.exists(done):
                    setup_bootstd_images(config, log)
                    created = True
                    open(done, 'w').close()
    except Exception as exc:  # pylint: disable=W0703
        if required:
            raise
        log.warning(f'Cannot create the bootstd images: {exc}')
    bootstd_images_done = True
    return created

@pytest.mark.buildconfigspec('cmd_bootflow')
@pytest.mark.buildconfigspec('sandbox')
def test_ut_dm_init_bootstd(u_boot_config, u_boot_log):
    """Initialise data for bootflow tests

    Args:
        u_boot_config (ArbitraryAttributeContainer): Configuration
        u_boot_log (multiplexed_log.Logfile): Log to write to
    """
    ensure_bootstd_images(u_boot_config, u_boot_log, True)

@pytest.fixture(name="ut_ubman")
def ut_ubman_fixture(ubman, ut_subtest):
    """Fixture to create the images a test needs and to restart the sandbox
    after known problematic tests.

    Args:
        ubman (ConsoleBase): U-Boot console
        ut_subtest (str): test to be executed via command ut, e.g 'foo bar' to
            execute command 'ut foo bar'
    """

    # test_ut_dm_init_bootstd() is not selected when a test is run on its own
    # with -k. Most bootstd tests don't use the images, so if they cannot be
    # created (e.g. a host tool is missing), let the test run anyway. Restart
    # so that the new images are picked up
    if ut_subtest.startswith('bootstd '):
        if ensure_bootstd_images(ubman.config, ubman.log, False):
            ubman.restart_uboot()

    yield ubman

    if ut_subtest in ("bootstd bootflow_cmd_boot", "bootstd bootflow_scan_boot",
                      "bootstd bootflow_scan_extlinux",
                      "bootstd bootflow_efi_mgr_err"):
        ubman.restart_uboot()


def test_ut(ut_ubman, ut_subtest):
    """Execute a "ut" subtest.

    The subtests are collected in function generate_ut_subtest() from linker
    generated lists by applying a regular expression to the lines of file
    u-boot.sym. The list entries are created using the C macro UNIT_TEST().

    Strict naming conventions have to be followed to match the regular
    expression. Use UNIT_TEST(foo_test_bar, _flags, foo_test) for a test bar in
    test suite foo that can be executed via command 'ut foo bar' and is
    implemented in C function foo_test_bar().

    Args:
        ut_ubman (ConsoleBase): U-Boot console
        ut_subtest (str): test to be executed via command ut, e.g 'foo bar' to
            execute command 'ut foo bar'
    """

    flags = '-L ' if ut_ubman.config.leak_check else ''

    if ut_subtest == 'hush hush_test_simple_dollar':
        # ut hush hush_test_simple_dollar prints "Unknown command" on purpose.
        with ut_ubman.disable_check('unknown_command'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
        assert 'Unknown command \'quux\' - try \'help\'' in output
    elif ut_subtest in ('cmd cmd_test_help_abbrev', 'cmd cmd_test_help_many',
                        'cmd cmd_test_help_unknown'):
        # these help sub-tests print "Unknown command" on purpose.
        with ut_ubman.disable_check('unknown_command'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest in ('cmd cmd_test_setenv_error',
                        'cmd cmd_test_setenv_force'):
        # these setenv sub-tests print "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'cmd cmd_test_env_print_missing':
        # ut cmd cmd_test_env_print_missing prints "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'cmd cmd_test_run_missing':
        # ut cmd cmd_test_run_missing prints "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'setexpr setexpr_test_regex_missing':
        # ut setexpr setexpr_test_regex_missing prints "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'cmd cmd_test_showvar_missing':
        # ut cmd cmd_test_showvar_missing prints "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'cmd cmd_test_uuid_badname':
        # ut cmd cmd_test_uuid_badname prints "## Error:" on purpose.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest == 'cmd cmd_test_version_base':
        # ut cmd cmd_test_version_base prints the sign-on message on purpose.
        with ut_ubman.disable_check('main_signon'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    elif ut_subtest in ('dm dm_test_lwip_net_loop',
                        'dm dm_test_lwip_tftp_protocol',
                        'dm dm_test_tftp_download_only'):
        # An '## Error: ...' message is expected.
        with ut_ubman.disable_check('error_notification'):
            output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    else:
        output = ut_ubman.run_command(f'ut {flags}' + ut_subtest)
    assert output.endswith('failures: 0')
    lastline = output.splitlines()[-1]
    if "skipped: 0," not in lastline:
        match = re.search(r'skipped:\s*(\d+),', lastline)
        if match:
            count = match.group(1)
            pytest.skip(f'Test {ut_subtest} has {count} skipped sub-test(s).')
