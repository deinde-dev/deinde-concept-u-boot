.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: errata (command)

errata command
==============

Synopsis
--------

::

    errata

Description
-----------

The errata command reports the silicon errata work-arounds which are in
place for the board it runs on. It is an MPC85xx and QorIQ command: each of
those SoCs has a published errata list, and U-Boot works around a good many
of them during initialisation, so this is how to see which ones the build in
front of you deals with.

It only reports. Nothing is applied or undone by running it, and it prints
one line per erratum, of the form::

    Work-around for Erratum <name> enabled

Which lines appear is decided three ways:

* most are fixed at build time, by the CONFIG_SYS_FSL_ERRATUM_* symbols the
  SoC's Kconfig entry selects. The work-around is compiled in, so the line
  simply records that
* some are decided at run time from the system version register, since an
  erratum is often fixed in a later revision of the silicon. The work-around
  is compiled in either way, and the line appears only where the revision
  needs it
* two of them — A004849 and A004580 — are applied by the pre-boot
  initialisation rather than by U-Boot, so the command reads back the
  registers the PBI should have written. Where those do not hold the
  expected values it reports
  'Work-around for Erratum A004849 is not enabled' instead

Not every erratum U-Boot handles has a line here, so an absent name does not
mean the work-around is absent. A board whose SoC needs none of the errata
the command knows prints nothing at all and still succeeds.

The command takes no arguments. Any argument, option or not, shows the usage
message, and it is not repeatable, so pressing Enter at the prompt does not
show the list again.

Example
-------

The output below is derived from the code and from the errata which the
Kconfig entry for the T2080 selects, rather than captured, since no MPC85xx
board can be run in a test environment. This is T2080RDB with a revision 1
part, where the A006379 line is one the revision calls for; the A007212 line
appears only where the pre-boot initialisation has set the PLL ratio the
work-around wants::

    => errata
    Work-around for Erratum ESDHC111 enabled
    Work-around for Erratum A006593 enabled
    Work-around for Erratum A006379 enabled
    Work-around for Erratum A007212 enabled
    Work-around for Erratum A007907 enabled
    Work-around for Erratum A007815 enabled

Configuration
-------------

The command is only available if CONFIG_CMD_ERRATA=y, which is default y and
needs CONFIG_MPC85xx=y. Fifteen builds turn it off: the twelve P1020RDB ones,
socrates, turris_1x_nor and qemu-ppce500.

Return value
------------

The return value $? is 0 (true), unless an argument is given, in which case
the command shows its usage message and $? is 1 (false). A work-around which
the command finds missing is reported in its line and does not change $?.

See also
--------

* :doc:`reginfo<../reginfo>` for the memory map and bus registers of the same
  SoCs
* :doc:`bdinfo<../bdinfo>` for the board's own addresses and clock rates
* :doc:`cpu<../cpu>` for the CPU cores, whose revision decides some of these
  lines
