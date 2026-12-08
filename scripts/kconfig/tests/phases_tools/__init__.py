# SPDX-License-Identifier: GPL-2.0+
"""
U-Boot: options for the host tools, defined with 'phases tools'

The host tools are not a phase of U-Boot, but have options of their own, with
TOOLS as the prefix, e.g. TOOLS_FIT. Listing 'tools' in a 'phases' line
creates that symbol from the entry, in the same way as for a phase.

This checks that:
- 'tools' creates the TOOLS_ symbol, with the attributes of the entries which
  list it
- an option for the host tools can have different attributes from the
  others, e.g. always being enabled
- the entry refers to the TOOLS_ symbol of a phased option, and to an option
  with no phases by its own name
- 'all' does not include the host tools, so an option with 'phases all' is
  off there
- the menu for the host tools has no prompt, since none of its options has
  one

The files which syncconfig writes show that the host tools see each TOOLS_
symbol without its prefix.
"""


def test_config(conf):
    assert conf.olddefconfig('config') == 0
    assert conf.config_matches('expected_config')


def test_dump(conf):
    assert conf.dump() == 0
    assert conf.stdout_matches('expected_dump')


def test_syncconfig(conf):
    # KCONFIG_SPL makes syncconfig write the configuration of each phase too
    assert conf.syncconfig('expected_config',
                           extra_env={'KCONFIG_SPL': '1'}) == 0
    assert conf.file_matches('auto.conf', 'expected_auto_conf')
    assert conf.file_matches('auto_spl.conf', 'expected_auto_spl_conf')
    assert conf.file_matches('auto_tools.conf', 'expected_auto_tools_conf')
