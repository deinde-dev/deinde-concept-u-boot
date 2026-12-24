.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: psc (command)

psc command
===========

Synopsis
--------

::

    psc <index> en
    psc <index> di
    psc <index> domain

Description
-----------

The psc command drives the Power Sleep Controller of a TI Keystone 2 SoC
directly, so that a module can be clocked, or a whole power domain put to
sleep, from the command line. It is the counterpart for Keystone 2 of what
:doc:`pd<../ti/pd>` does for a K3 device, and like that command it writes the
controller's registers itself rather than asking any firmware.

The index means different things in the three forms, and the command cannot
tell which was meant:

en
    Power up Local Power Sleep Controller (LPSC) module *index*, bringing its
    power domain up first if it is not already on. A module which is on
    already is left alone.

di
    Put LPSC module *index* back into its reset-disabled state. A module
    which is off already is left alone.

domain
    Put Global Power Sleep Controller (GPSC) domain *index* into sleep. The
    domain numbers are not the module numbers, so the same index names
    something different here.

There is no form which enables a domain on its own: the *en* form brings the
domain of the module up as part of powering the module, which is what the
hardware requires.

Both numbers are those of the technical reference manual for the SoC. The
command does not check them, so an index past the end of the controller's
tables makes it read and write registers which belong to something else.

Each form prints the function it called and whether it succeeded. The failure
is the 100 millisecond timeout waiting for the controller to leave its
transitional state, which also covers a module the SoC does not implement.

Example
-------

Powering up the module the long help names, which on a K2HK is the one
clocking the multicore shared memory controller. The output is derived from
the code rather than captured, since no Keystone 2 board is available here::

    => psc 14 en
    psc_enable_module(14) - OK

Putting it back as it was, and then sending a domain to sleep::

    => psc 14 di
    psc_disable_module(14) - OK
    => psc 2 domain
    psc_disable_domain(2) - OK

A module which never leaves its transitional state, after the command has
waited out the timeout::

    => psc 30 en
    psc_enable_module(30) - ERROR

Configuration
-------------

The command is built for every Keystone 2 board and has no Kconfig symbol of
its own: arch/arm/mach-keystone/Makefile adds cmd_clock.o to every build
which is not an xPL one.

Return value
------------

The return value $? is set to 0 (true) whether the controller reports OK or
ERROR: the verdict is in the message rather than in the status. It is set to
1 (false) when the command is given other than two arguments, or a second
argument which is none of *en*, *di* and *domain*, in which case it shows its
usage message and touches no register.

See also
--------

* :doc:`pd<../ti/pd>` for the same job on a TI K3 SoC, whose listing names the
  controllers, domains and modules this command takes by number
* :doc:`pllset<pllset>` for the PLLs feeding the modules this command powers
* :doc:`getclk<getclk>` for the rates those PLLs end up at
