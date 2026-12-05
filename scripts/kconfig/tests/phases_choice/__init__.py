# SPDX-License-Identifier: GPL-2.0+
"""
U-Boot: a choice which is defined once for several phases

A choice with a 'phases' line has a choice of its own in each phase listed,
holding that phase's version of each option in the choice. The options take
the phases of the choice, so they need no 'phases' line of their own, but an
option can list some of those phases if it is not in all of them.

This checks that:
- each phase has its own choice, with its own value
- an option in the choice can have only some of the choice's phases
- the default and 'depends on' of the choice use the symbols for the phase
- an option which depends on one in the choice uses the one for its phase
- a choice can be left out of the primary phase

The dump shows the choices which are created for each phase.
"""


def test_config(conf):
    assert conf.olddefconfig('config') == 0
    assert conf.config_matches('expected_config')


def test_dump(conf):
    assert conf.dump() == 0
    assert conf.stdout_matches('expected_dump')
