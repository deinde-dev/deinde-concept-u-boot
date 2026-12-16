# SPDX-License-Identifier: GPL-2.0+
"""
U-Boot: uses of 'phases' which are not supported

An option with a 'phases' line needs one in each of its entries, so that it is
clear which phases each entry applies to. An option inside a choice can only
have phases which the choice has, or just the primary phase if the choice
has none. A symbol which comes from a 'phases' line, e.g. SPL_DM, or TOOLS_CRC
from 'phases tools', cannot have an entry of its own.

Each should fail with an error message.
"""


def test(conf):
    assert conf.oldaskconfig() != 0
    assert conf.stderr_contains('expected_stderr')
