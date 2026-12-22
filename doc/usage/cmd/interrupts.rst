.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: interrupts (command)

interrupts command
==================

Synopsis
--------

::

    interrupts <on|off>

Description
-----------

The interrupts command turns the CPU's handling of interrupts on or off. It
calls the architecture's enable_interrupts() or disable_interrupts()
function and prints nothing; use :doc:`irqinfo<irqinfo>` to see the result.

U-Boot polls the devices it uses rather than waiting to be interrupted, so
interrupts are off for most of its life. The command is mainly a way of
checking a board's interrupt handling while it is being brought up, and of
turning interrupts off again before handing over to an operating system.

on
    Enable interrupts.

off
    Disable interrupts.

Anything else shows the usage message and leaves the setting alone.

What the two functions do depends on the architecture:

x86
    'sti' and 'cli', so the setting is the interrupt flag in EFLAGS.

PowerPC
    MSR_EE is set or cleared.

Nios II
    STATUS_IE is set or cleared in the status control register.

Sandbox
    Sandbox has no interrupts, so only the setting itself is recorded, for
    irqinfo to show.

Configuration
-------------

The command is only available if CONFIG_CMD_IRQ=y, which provides
:doc:`irqinfo<irqinfo>` as well. The option is available on Nios II,
PowerPC, sandbox and x86, and is implied by PowerPC and x86.

Example
-------

This is on sandbox, where irqinfo reports the setting::

    => irqinfo
    Interrupts are disabled
    Sandbox has no interrupt handlers
    => interrupts on
    => irqinfo
    Interrupts are enabled
    Sandbox has no interrupt handlers
    => interrupts off
    => irqinfo
    Interrupts are disabled
    Sandbox has no interrupt handlers

An argument which is neither 'on' nor 'off' shows the usage message::

    => interrupts nonsense
    interrupts - enable or disable interrupts

    Usage:
    interrupts [on, off]

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. It is set to
1 (false) if no argument is given, or if the argument is neither 'on' nor
'off'.

See also
--------

* :doc:`irqinfo<irqinfo>` for the interrupt handlers which are installed
* :doc:`ioapic<x86/ioapic>` for the routing of each interrupt pin on x86
* :doc:`exception<exception>` for causing a CPU exception on purpose
