# SPDX-License-Identifier: GPL-2.0+
"""
U-Boot: an option for the primary phase only, in a choice without phases

An option in a choice without a 'phases' line can have 'phases' with just the
primary phase. It stays in the choice, but is left out of the other phases.

This checks that:
- the option is in the choice as usual
- the option is left out of SPL, while the other option in the choice is not
- an SPL entry which refers to the option sees it as off
"""


def test_config(conf):
    assert conf.olddefconfig('config') == 0
    assert conf.config_matches('expected_config')


def test_syncconfig(conf):
    # KCONFIG_SPL makes syncconfig write the configuration of each phase too
    assert conf.syncconfig('expected_config',
                           extra_env={'KCONFIG_SPL': '1'}) == 0
    assert conf.file_matches('auto.conf', 'expected_auto_conf')
    assert conf.file_matches('auto_spl.conf', 'expected_auto_spl_conf')
