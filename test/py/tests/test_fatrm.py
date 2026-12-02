# SPDX-License-Identifier:      GPL-2.0+
#
# Copyright 2026 Simon Glass <sjg@chromium.org>

""" Tests for the fatrm command

The tests themselves are C code in test/cmd/fatrm.c, since all they need
from Python is an empty filesystem image. Each test writes to the image, so
each gets one of its own, which is checked with fsck.fat afterwards.
"""

import pytest
from tests.fs_helper import FsHelper
from tests.test_fs.fstest_helpers import assert_fs_integrity


@pytest.mark.boardspec('sandbox')
@pytest.mark.buildconfigspec('cmd_fat')
@pytest.mark.buildconfigspec('fat_write')
class TestFatrm:
    """Tests for the fatrm command"""

    @pytest.fixture
    def fat_image(self, u_boot_config):
        """Create an empty FAT image for the tests to fill and empty again

        Args:
            u_boot_config (u_boot_config): U-Boot configuration

        Yields:
            str: Path to the FAT image
        """
        with FsHelper(u_boot_config, 'vfat', 1, 'test_fatrm') as fsh:
            fsh.mk_fs()
            yield fsh.fs_img

            # whatever the test deleted, the filesystem must still be sound
            assert_fs_integrity('fat12', fsh.fs_img)

    def test_fatrm_base(self, ubman, fat_image):
        """Check that fatrm deletes a file and leaves the rest alone"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_base', fs_image=fat_image)

    def test_fatrm_path(self, ubman, fat_image):
        """Check that a path reaches into a directory"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_path', fs_image=fat_image)

    def test_fatrm_dir(self, ubman, fat_image):
        """Check that a directory goes only once it is empty"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_dir', fs_image=fat_image)

    def test_fatrm_missing(self, ubman, fat_image):
        """Check that a file which is not there is reported"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_missing', fs_image=fat_image)

    def test_fatrm_root(self, ubman, fat_image):
        """Check that the root directory cannot be deleted"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_root', fs_image=fat_image)

    def test_fatrm_usage(self, ubman, fat_image):
        """Check that fatrm shows its usage message when it cannot go on"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_usage', fs_image=fat_image)

    def test_fatrm_badopt(self, ubman, fat_image):
        """Check that fatrm refuses an option, since it has none"""
        ubman.run_ut('cmd', 'cmd_test_fatrm_badopt', fs_image=fat_image)
