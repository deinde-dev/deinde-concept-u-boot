# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the fatmkdir command

The tests themselves are C code in test/cmd/fatmkdir.c, since all they need
from Python is an empty filesystem image. Each test writes to the image, so
each gets one of its own, which is checked with fsck.fat afterwards.
"""

import pytest
from tests.fs_helper import FsHelper
from tests.test_fs.fstest_helpers import assert_fs_integrity


@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_fat')
@pytest.mark.buildconfigspec('fat_write')
class TestFatmkdir:
    """Tests for the fatmkdir command"""

    @pytest.fixture
    def fat_image(self, u_boot_config):
        """Create an empty FAT image for the tests to fill and empty again

        Args:
            u_boot_config (u_boot_config): U-Boot configuration

        Yields:
            str: Path to the FAT image
        """
        with FsHelper(u_boot_config, 'vfat', 1, 'test_fatmkdir') as fsh:
            fsh.mk_fs()
            yield fsh.fs_img

            # whatever the test created, the filesystem must still be sound
            assert_fs_integrity('fat12', fsh.fs_img)

    def test_fatmkdir_base(self, ubman, fat_image):
        """Check that a new directory can be listed and written to"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_base', fs_image=fat_image)

    def test_fatmkdir_exists(self, ubman, fat_image):
        """Check that a directory which is already there is refused"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_exists', fs_image=fat_image)

    def test_fatmkdir_path(self, ubman, fat_image):
        """Check that only one level of a path is created at a time"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_path', fs_image=fat_image)

    def test_fatmkdir_name(self, ubman, fat_image):
        """Check how the FAT rules on filenames show through the command"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_name', fs_image=fat_image)

    def test_fatmkdir_baddev(self, ubman, fat_image):
        """Check that a device which is not there is reported"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_baddev', fs_image=fat_image)

    def test_fatmkdir_usage(self, ubman, fat_image):
        """Check that fatmkdir shows its usage message when it cannot go on"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_usage', fs_image=fat_image)

    def test_fatmkdir_badopt(self, ubman, fat_image):
        """Check that fatmkdir refuses an option, since it has none"""
        ubman.run_ut('cmd', 'cmd_test_fatmkdir_badopt', fs_image=fat_image)
