.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mfgr_fuse (command)

mfgr_fuse command
=================

Synopsis
--------

::

    mfgr_fuse

Description
-----------

The mfgr_fuse command programs the boot configuration of an Apalis or
Colibri iMX6 module, as the production line does once for each module. It
shows four words of the i.MX 6 one-time-programmable memory first, then
writes the boot configuration and sets the bit which makes the boot ROM use
it.

The words it shows are:

0, 5
    OCOTP_CFG4, which holds the BOOT_CFG bytes: the boot device, the port it
    is on and how it is addressed

0, 6
    OCOTP_CFG5, whose bit 4 is BT_FUSE_SEL. The boot ROM takes its boot
    source from the fuses when that bit is set and from the boot-mode pins
    when it is not

4, 3 and 4, 2
    the two words which can hold an Ethernet address. These modules keep
    theirs in the Toradex config block instead, so both normally read as
    zero

The command then writes 0x00005062 to word 0, 5 and 0x00000010 to word 0, 6,
in that order, so that the configuration is in place before the ROM is told
to read it.

This cannot be undone. A fuse bit which has been programmed stays
programmed, and a module whose BT_FUSE_SEL is set can no longer be
redirected with the boot-mode pins. The command therefore refuses to do
anything on a module which already has that bit, and it takes no argument
and asks no question: it is meant to be run from a production script and not
by hand.

Example
-------

The output is derived from the code rather than captured, since these
modules cannot be run in a test lab.

On an unfused module::

    => mfgr_fuse
    Fusing...
    Fuse 0, 5:        0
    Fuse 0, 6:        0
    Fuse 4, 3:        0
    Fuse 4, 2:        0
    done.
    =>

On one which has been through this already::

    => mfgr_fuse
    Fusing...
    Fuse 0, 5:     5062
    Fuse 0, 6:       10
    Fuse 4, 3:        0
    Fuse 4, 2:        0
    BT_FUSE_SEL already fused, will do nothing
    failed.
    =>

Configuration
-------------

The command is built for the Apalis iMX6 and Colibri iMX6 modules, whose
board code builds do_fuse.c unconditionally in the main U-Boot build. There
is no option for it. It reaches the fuses through the fuse API, so it needs
CONFIG_MXC_OCOTP=y, which both modules have.

Return value
------------

The return value $? is 0 (true), reported as *done.*, when both words are
programmed. It is 1 (false), reported as *failed.*, when BT_FUSE_SEL is
already set and when either write fails.

Any argument at all shows the usage message, the command taking none.

See also
--------

* :doc:`fuse<../fuse>` for reading and writing the same memory a word at a
  time
* :doc:`updt_fuse<updt_fuse>` for adding the fast-boot bit to the boot
  configuration this command writes
* :doc:`pf0100_otp_prog<pf0100_otp_prog>` for the power-management chip's own
  fuses, which the same production step programs
* :doc:`cfgblock<cfgblock>` for the production data which goes with these
  fuses, and which holds the module's Ethernet address
