# SPDX-License-Identifier: GPL-2.0+
# Copyright 2021 Google LLC
# Written by Simon Glass <sjg@chromium.org>

import pytest
import re
import utils

# This is only a partial test - coverting 64-bit sandbox. It does not test
# big-endian images, nor 32-bit images
@pytest.mark.boardspec('sandbox')
def test_event_dump(ubman):
    """Test that the "help" command can be executed."""
    sandbox = ubman.config.build_dir + '/u-boot'
    out = utils.run_and_log(ubman, ['scripts/event_dump.py', sandbox])
    expect = '''.*Event type            Id                              Source location
--------------------  ------------------------------  ------------------------------
EVT_BOARD_LATE_INIT   sandbox_check_ec_setup_acpi     .*board/sandbox/sandbox.c:.*
EVT_BOOT_OS_PREP      vbe_req_os_prep                 .*boot/vbe_request.c:.*
EVT_CONSOLE_READY     sysreset_show_status            .*drivers/sysreset/sysreset-uclass.c:.*
EVT_DM_POST_PROBE     efi_disk_probe                  .*lib/efi_loader/efi_disk.c:.*
EVT_DM_PRE_REMOVE     dm_mdio_mux_parent_pre_remove   .*net/mdio-mux-uclass.c:.*
EVT_DM_PRE_REMOVE     efi_disk_remove                 .*lib/efi_loader/efi_disk.c:.*
EVT_FT_FIXUP          abrec_ft_fixup                  .*boot/vbe_abrec_fixup.c:.*
EVT_FT_FIXUP          bootmeth_vbe_ft_fixup           .*boot/vbe_request.c:.*
EVT_FT_FIXUP          bootmeth_vbe_simple_ft_fixup    .*boot/vbe_simple_os.c:.*
EVT_LAST_STAGE_INIT   alloc_write_acpi_tables         .*lib/acpi/acpi_table.c:.*
EVT_LAST_STAGE_INIT   debug_announce                  .*drivers/debug/debug-uclass.c:.*
EVT_LAST_STAGE_INIT   efi_block_device_create         .*lib/efi_driver/efi_block_device.c:.*
EVT_LAST_STAGE_INIT   efi_sandbox_init                .*lib/efi_client/sandbox.c:.*
EVT_LAST_STAGE_INIT   install_smbios_table            .*lib/efi_loader/efi_smbios.c:.*
EVT_LAST_STAGE_INIT   last_stage_init                 .*arch/sandbox/cpu/start.c:.*
EVT_LAST_STAGE_INIT   tpm_evt_autostart               .*lib/tpm_autostart.c:.*
EVT_LAST_STAGE_INIT   vfs_init                        .*fs/vfs.c:.*
EVT_MAIN_LOOP         sandbox_run_cmdline             .*arch/sandbox/cpu/start.c:.*
EVT_MISC_INIT_F       sandbox_early_getopt_check      .*arch/sandbox/cpu/start.c:.*
EVT_RNG_SEED          h_rng_seed                      .*test/cmd/fdt.c:.*
EVT_SETTINGS_R        sandbox_settings                .*board/sandbox/sandbox.c:.*
EVT_TEST              h_adder_simple                  .*test/common/event.c:'''
    assert re.match(expect, out, re.MULTILINE) is not None
