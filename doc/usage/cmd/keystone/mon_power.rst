.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: mon_power (command)

mon_power command
=================

Synopsis
--------

::

    mon_power <coreid> <oper>

Description
-----------

The mon_power command asks the boot monitor of a TI Keystone 2 SoC to power
one of the secondary ARM cores on or off. It is the interface Linux uses to
bring the other cores up, exercised by hand: the command issues the same
secure monitor call, so it only does anything once
:doc:`mon_install<mon_install>` has put the monitor in place.

*coreid* is the core to act on, 1 to 3, core 0 being the one U-Boot is
running on. *oper* is 1 to power the core on and 0 to power it off. Both are
read as hexadecimal, and any non-zero *oper* means on.

A core powered on this way is given core_spin() as its entry point, which is
a dsb, isb and wfi loop in U-Boot's own text. So the core comes out of reset,
waits for an interrupt and does nothing else; the command is a way of
checking that the monitor answers, not a way of running code on another core.

The two directions do not report alike. Powering on reports whether the
monitor accepted the call, while powering off reports success whatever the
monitor returns, so a refused power-off looks the same as one that worked.

Example
-------

Powering the second core on and off again on a k2hk_evm which has the
monitor installed. The output is derived from the code rather than captured,
since no Keystone 2 board is available here::

    => mon_power 1 1
    core 1 powered on successfully
    => mon_power 1 0
    core 1 powered off successfully

A core the monitor refuses to power on, which is what a core already running,
or a core the part does not have, looks like::

    => mon_power 3 1
    core 3 power on failure

Configuration
-------------

The command is built for every Keystone 2 board and has no Kconfig symbol of
its own: arch/arm/mach-keystone/Makefile adds cmd_mon.o to every build which
is not an xPL one.

Return value
------------

The return value $? is set to 0 (true) whether the monitor accepted the call
or refused it: the verdict is in the message rather than in the status. It is
set to 1 (false) only when the command is given fewer than two arguments, in
which case it shows its usage message.

See also
--------

* :doc:`mon_install<mon_install>` for installing the monitor this command
  calls, without which the call goes nowhere
* :doc:`smc<../smc>` for issuing a secure monitor call by hand on an Arm board
  whose firmware follows the SMC calling convention
