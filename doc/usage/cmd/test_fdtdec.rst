.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: test_fdtdec (command)

test_fdtdec command
===================

Synopsis
--------

::

    test_fdtdec

Description
-----------

The test_fdtdec command runs a few self-checks on the fdtdec library, which
reads values out of the devicetree. The checks build devicetree blobs of their
own in memory, so they do not look at the devicetree the board is running with.

Two groups of checks run:

fdtdec_find_aliases_for_id()
    Each check builds a devicetree holding an */aliases* node and a number of
    *i2c* nodes, then asks for the nodes of that type in alias order. The
    checks cover aliases pointing at nodes which do not exist, gaps in the
    alias numbering, nodes with no alias at all, nodes whose *status* property
    is *disabled*, and several aliases pointing at the same node.

fdtdec_set_carveout() and fdtdec_get_carveout()
    Each check writes a reserved memory region to a devicetree and reads it
    back, with each combination of one or two *#address-cells* and
    *#size-cells*. A region which needs more than 32 bits of address is
    expected to be refused where only one address cell is available.

Every check prints a line describing what it covers, ending in *pass*. The
command stops at the first failure, printing the function and the check which
failed, so a run which reaches *Test passed* has run every check.

The command runs the checks in whichever build it is part of, so it reports
what that build's fdtdec does: the carveout checks which need two address
cells are the only ones which run where CONFIG_PHYS_64BIT is enabled.

Some of this ground is covered by the *fdtdec* unit tests in
test/dm/fdtdec.c, which run with :doc:`ut<ut>`: dm_test_fdtdec_set_carveout
checks fdtdec_set_carveout() against the board's own devicetree, and
dm_test_fdtdec_alias_seq checks the other alias functions. The command
remains the only coverage of fdtdec_find_aliases_for_id(), and of the carveout
functions with a devicetree whose cell counts can be chosen.

Example
-------

This shows a run on sandbox::

    => test_fdtdec
    aliases=, nodes=, expect=: pass
    aliases=1e 3d, nodes=, expect=: pass
    aliases=0a 1b, nodes=ab, expect=ab: pass
    aliases=0a 1c, nodes=ab, expect=ab: pass
    aliases=1c, nodes=ab, expect=ab: pass
    aliases=1b, nodes=ab, expect=ab: pass
    aliases=0b, nodes=ab, expect=ba: pass
    aliases=0b 2d, nodes=dbc, expect=bcd: pass
    aliases=0d 3a 1c 2b, nodes=dbac, expect=dcba: pass
    aliases=1b 3d, nodes=dbc, expect=cb d: pass
    aliases=1e 3d, nodes=dbc, expect=bc d: pass
    aliases=, nodes=dbac, expect=dbac: pass
    aliases=0d 3a 1c 2b, nodes=dBac, expect=dc a: pass
    aliases=0b 2d, nodes=DBc, expect=c: pass
    aliases=0b 4d 2c, nodes=DBc, expect=  c: pass
    aliases=2a 1a 0a, nodes=a, expect=  a: pass
    aliases=0a 1a 2a, nodes=a, expect=a: pass
    carveout: 0x0000000180000000-0x000000018fffffff na=2 ns=1: pass
    carveout: 0x0000000180000000-0x000000018fffffff na=2 ns=2: pass
    Test passed

In the alias lines, each node is a letter, with 'a' standing for node 0, 'b'
for node 1 and so on. The *aliases* field gives the alias assignments as pairs
of an alias number and the node it points to, an upper-case letter in *nodes*
makes that node disabled, and *expect* gives the nodes the library is expected
to return, in order, with a space for a position with no node. In the carveout
lines, *na* and *ns* are the number of address and size cells the devicetree
uses.

Configuration
-------------

The command is only available if CONFIG_TEST_FDTDEC=y. It is enabled on
sandbox and is mostly useful there.

Return value
------------

The return value $? is set to 0 (true) if every check passes. If any check
fails, $? is set to 1 (false).

See also
--------

* :doc:`ut<ut>` for the unit tests, which cover some of the same functions
* :doc:`fdt<fdt>` for reading and changing the devicetree U-Boot is running
  with, which these checks do not touch
