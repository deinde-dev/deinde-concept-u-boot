.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: hvc (command)

hvc command
===========

Synopsis
--------

::

    hvc <fid> [arg1 ... arg6] [id]

Description
-----------

The hvc command issues a Hypervisor Call, which hands control to the
hypervisor U-Boot is running under and reports what comes back. It is the
same call as :doc:`smc<smc>`, made through the other conduit: the Arm SMC
Calling Convention (SMCCC) gives both the same function IDs, the same
argument registers and the same results, and leaves it to the caller to pick
the conduit the service listens on.

A board running directly on the hardware has no hypervisor to call, so the
call traps and the command is only useful where U-Boot is a guest.

fid
    function ID, in hex, as :doc:`smc<smc>` describes it

arg1 to arg6
    arguments of the call, in hex, passed in X1 to X6. Each defaults to zero.

id
    session ID, in hex, passed in W7. It defaults to zero.

Only the first four result registers are shown, as for :doc:`smc<smc>`. A
function the hypervisor does not implement comes back as -1 in the first of
them, which prints as 0xffffffffffffffff on a 64-bit board.

Example
-------

This is on sandbox, which has nothing below it to call: every function ID,
including the version of the calling convention which an implementation must
provide, is reported as not supported::

    => hvc 80000000
    Res:  0xffffffffffffffff 0x0 0x0 0x0

The command itself succeeds, the refusal being the hypervisor's answer
rather than an error of the command::

    => echo $?
    0

Configuration
-------------

The command is only available if CONFIG_CMD_HVC=y. It needs the calling
convention, so it depends on CONFIG_ARM_SMCCC on an Arm board, or on
CONFIG_SANDBOX_SMCCC for the emulation used by the tests.

Return value
------------

The return value $? is set to 0 (true) once the call has been made, whatever
the hypervisor answers. The value is 1 (false) only if no function ID is
given, in which case the command shows its usage message.

See also
--------

* :doc:`smc<smc>` for the same call made to secure firmware rather than to a
  hypervisor
* :doc:`smc64<smc64>` for the SMCCC v1.2 form of that call, which passes and
  returns more registers
