# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the fatwrite command

The tests themselves are C code in test/cmd/fatwrite.c, since all they need
from Python is a filesystem image. Each test writes to the image, so each
gets one of its own, which is checked with fsck.fat afterwards.
"""

import os

import pytest
from tests.fs_helper import FsHelper
from tests.test_fs.fstest_helpers import assert_fs_integrity

# Contents of docs/note.txt, 5 bytes including the newline
NOTE = 'note\n'


@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_fat')
@pytest.mark.buildconfigspec('fat_write')
class TestFatwrite:
    """Tests for the fatwrite command"""

    @pytest.fixture
    def fat_image(self, u_boot_config):
        """Create a FAT image holding a directory with a file in it

        Args:
            u_boot_config (u_boot_config): U-Boot configuration

        Yields:
            str: Path to the FAT image
        """
        with FsHelper(u_boot_config, 'vfat', 1, 'test_fatwrite') as fsh:
            os.mkdir(f'{fsh.srcdir}/docs')
            with open(f'{fsh.srcdir}/docs/note.txt', 'w',
                      encoding='ascii') as outf:
                outf.write(NOTE)
            fsh.mk_fs()
            yield fsh.fs_img

            # whatever the test wrote, the filesystem must still be sound
            assert_fs_integrity('fat12', fsh.fs_img)

    def test_fatwrite_base(self, ubman, fat_image):
        """Check that fatwrite creates a file and reports what it wrote"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_base', fs_image=fat_image)

    def test_fatwrite_part(self, ubman, fat_image):
        """Check the whole-device form of the partition"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_part', fs_image=fat_image)

    def test_fatwrite_offset(self, ubman, fat_image):
        """Check that writing up to the end leaves the file as long"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_offset', fs_image=fat_image)

    def test_fatwrite_truncate(self, ubman, fat_image):
        """Check that a write ending before the end truncates the file"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_truncate', fs_image=fat_image)

    def test_fatwrite_hole(self, ubman, fat_image):
        """Check that a write which would leave a hole is refused"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_hole', fs_image=fat_image)

    def test_fatwrite_subdir(self, ubman, fat_image):
        """Check that the filename reaches a subdirectory"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_subdir', fs_image=fat_image)

    def test_fatwrite_nodir(self, ubman, fat_image):
        """Check that a missing directory and a directory itself are refused"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_nodir', fs_image=fat_image)

    def test_fatwrite_full(self, ubman, fat_image):
        """Check that a write which does not fit leaves nothing behind"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_full', fs_image=fat_image)

    def test_fatwrite_usage(self, ubman, fat_image):
        """Check that fatwrite insists on a byte count"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_usage', fs_image=fat_image)

    def test_fatwrite_badopt(self, ubman, fat_image):
        """Check that fatwrite refuses an option, since it has none"""
        ubman.run_ut('cmd', 'cmd_test_fatwrite_badopt', fs_image=fat_image)
