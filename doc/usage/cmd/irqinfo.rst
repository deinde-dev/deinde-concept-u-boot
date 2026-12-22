.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: irqinfo (command)

irqinfo command
===============

Synopsis
--------

::

    irqinfo

Description
-----------

The irqinfo command shows what the architecture knows about its interrupts:
the handlers which are installed, the argument each is called with and the
number of times each has been called. Handlers are added with
irq_install_handler() and removed with irq_free_handler(), neither of which
has a command of its own, so a row appears here only for a driver which asks
for one. The command takes no arguments.

How much there is to show depends on the architecture:

32-bit x86
    The address and size of the interrupt descriptor table, the number of
    spurious interrupts seen and the last unknown IRQ, then a row for each
    installed handler.

64-bit x86
    Nothing at all; the command succeeds but shows no information.

Nios II
    A row for each of the 32 vectors which has a handler.

PowerPC
    Nothing; the command succeeds but shows no information.

Sandbox
    Whether interrupts have been enabled with the
    :doc:`interrupts<interrupts>` command, and a line saying that there are
    no handlers.

Configuration
-------------

The command is only available if CONFIG_CMD_IRQ=y, which provides the
:doc:`interrupts<interrupts>` command as well. The option is available on
Nios II, PowerPC, sandbox and x86, and is implied by PowerPC and x86.

Example
-------

This is QEMU's 32-bit x86 board, where U-Boot installs no handlers of its
own::

    => irqinfo
    IDT at 6feb820, size 7ff
    Spurious IRQ: 1, last unknown IRQ: 0
    Interrupt-Information:
    Nr  Routine   Arg       Count

The descriptor table sits wherever U-Boot has relocated itself to, so its
address differs from one board and one build to the next.

On sandbox the command reports the setting which the
:doc:`interrupts<interrupts>` command changes::

    => irqinfo
    Interrupts are disabled
    Sandbox has no interrupt handlers

Return value
------------

The return value $? is set to 0 (true). Since the command takes no
arguments, giving one shows the usage message and sets $? to 1 (false).

See also
--------

* :doc:`interrupts<interrupts>` for enabling and disabling interrupts
* :doc:`ioapic<x86/ioapic>` for the routing of each interrupt pin on x86
* :doc:`exception<exception>` for causing a CPU exception on purpose
