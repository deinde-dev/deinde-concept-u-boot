.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: smc (command)

smc command
===========

Synopsis
--------

::

    smc <fid> [arg1 ... arg6] [id]

Description
-----------

The smc command issues a Secure Monitor Call, which hands control to the
firmware running at a higher privilege level - Trusted Firmware-A on most
Arm boards - and reports what comes back. It is a way of exercising a
firmware interface by hand, for development and testing; U-Boot itself makes
the calls it needs from C.

The arguments follow the Arm SMC Calling Convention (SMCCC). The function ID
says which service is wanted and the rest are that service's own arguments,
so their meaning depends on the ID. Only the first four result registers are
shown, which is all a call before SMCCC v1.2 returns; see
:doc:`smc64<smc64>` for the wider form.

fid
    function ID, in hex. Bit 31 selects a fast call, bit 30 a 64-bit calling
    convention, and bits 24 to 29 the owner of the service: 0 for the
    architecture itself, 2 for the platform, 4 for a standard service such as
    PSCI.

arg1 to arg6
    arguments of the call, in hex, passed in X1 to X6. Each defaults to zero.

id
    secure OS ID or session ID, in hex, passed in W7. It defaults to zero.

The command reports whatever the monitor returns, including a refusal: a
function the monitor does not implement comes back as -1 in the first result
register, which prints as 0xffffffffffffffff on a 64-bit board.

Example
-------

This is on sandbox, which emulates a monitor rather than calling firmware.
Function ID 0x80000000 asks for the version of the calling convention, which
every implementation provides; 0x10002 is version 1.2::

    => smc 80000000
    Res:  0x10002 0x0 0x0 0x0

Function ID 0x80000001 asks whether another function is available, naming it
in the first argument. The convention's own version call is::

    => smc 80000001 80000000
    Res:  0x0 0x0 0x0 0x0

and a function which the monitor does not implement is refused::

    => smc 80000001 12345
    Res:  0xffffffffffffffff 0x0 0x0 0x0

Configuration
-------------

The command is only available if CONFIG_CMD_SMC=y. It needs a monitor to
call, so it depends on CONFIG_ARM_SMCCC on an Arm board, or on
CONFIG_SANDBOX_SMCCC for the emulated monitor used by the tests.

Return value
------------

The return value $? is set to 0 (true) once the call has been made, whatever
the monitor answers. A call which the monitor refuses is therefore a success
as far as the shell is concerned, with the refusal in the first result
register. The value is 1 (false) only if no function ID is given, in which
case the command shows its usage message.

See also
--------

* :doc:`smc64<smc64>` for the SMCCC v1.2 form, which passes and returns
  more registers
* :doc:`hvc<hvc>` for the same call made to a hypervisor rather than to
  secure firmware
* :doc:`mon_power<keystone/mon_power>` for the two calls a TI Keystone 2 board
  makes to its own boot monitor, which predates the calling convention
* :doc:`atf<cavium/atf>` for the ThunderX OEM calls, which this command can
  make by function ID
