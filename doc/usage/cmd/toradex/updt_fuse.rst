.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: updt_fuse (command)

updt_fuse command
=================

Synopsis
--------

::

    updt_fuse [-n]
    updt_fuse [-y]

Description
-----------

The updt_fuse command puts an Apalis or Colibri iMX6 module into fast boot
mode, by setting bit 4 of the boot configuration which
:doc:`mfgr_fuse<mfgr_fuse>` writes during production. It is meant to be run
once when a module is updated to a board support package which expects that
mode.

The command shows the word it is about to change, word 5 of fuse bank 0,
which is OCOTP_CFG4. Where bit 4 is already set there is nothing to do and
the command says so. Otherwise it writes 0x00005072, which sets that bit on
top of the 0x00005062 the production line fuses; a fuse word can only gain
bits, so writing the whole word is the same as setting the one.

This cannot be undone, and the module cannot then run an older board support
package without one. The command therefore explains that and asks before
going ahead, unless the answer is given on the command line.

-n
    report that the command exists and do nothing else. A script can use
    this to tell a module which has the command from one which does not,
    without risking a fuse

-y
    go ahead without asking

Only one of the two can be given: the command takes a single argument, so
anything more shows the usage message.

Example
-------

The output is derived from the code rather than captured, since these
modules cannot be run in a test lab.

Asking whether the command is there::

    => updt_fuse -n
    =>

Fusing a module which has been through production but not through this::

    => updt_fuse
    Fuse 0, 5:     5062
    Warning: Programming fuses is an irreversible operation!
             Updating to fast boot mode prevents easy
             downgrading to previous BSP versions.

    Really perform this fuse programming? <y/N>
    y
    Fusing fast boot mode...
    done.
    =>

The same again, which finds the bit already set::

    => updt_fuse
    Fuse 0, 5:     5072
    Fast boot mode already fused, no need to fuse
    =>

Answering anything but *y* leaves the fuses alone::

    => updt_fuse
    Fuse 0, 5:     5062
    Warning: Programming fuses is an irreversible operation!
             Updating to fast boot mode prevents easy
             downgrading to previous BSP versions.

    Really perform this fuse programming? <y/N>
    n
    =>

Configuration
-------------

The command is built for the Apalis iMX6 and Colibri iMX6 modules, whose
board code builds do_fuse.c unconditionally in the main U-Boot build. There
is no option for it. It reaches the fuses through the fuse API, so it needs
CONFIG_MXC_OCOTP=y, which both modules have.

Return value
------------

The return value $? is 0 (true) when the word is programmed, when *-n* is
given and when the bit is already set, the last two doing nothing.

It is 1 (false) when the question is answered with anything but *y*, which
the command does not report beyond the echoed answer. Where the write itself
fails the command reports *failed.* and hands back the error the fuse API
gave it, which is a failure as well.

Any further argument shows the usage message.

See also
--------

* :doc:`mfgr_fuse<mfgr_fuse>` for the boot configuration this bit is added
  to, which the production line fuses
* :doc:`fuse<../fuse>` for reading and writing the same memory a word at a
  time
* :doc:`cfgblock<cfgblock>` for the module's production data, which the same
  line writes
