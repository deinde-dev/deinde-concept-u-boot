.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: smc64 (command)

smc64 command
=============

Synopsis
--------

::

    smc64 <fid> [arg1 ... arg17]

Description
-----------

The smc64 command issues a Secure Monitor Call following version 1.2 or
later of the Arm SMC Calling Convention (SMCCC), which passes arguments in
X0 to X17 and returns results in the same eighteen registers. Earlier
versions use eight argument registers and four result registers; see
:doc:`smc<smc>` for that form.

The wider form matters for services which have more to say than four
registers hold, so the command prints all eighteen results, in groups of
four.

fid
    function ID, in hex, as :doc:`smc<smc>` describes it

arg1 to arg17
    arguments of the call, in hex, passed in X1 to X17. Each defaults to
    zero.

A monitor which predates SMCCC v1.2 leaves the upper registers untouched,
so ask it for its version before reading anything beyond the fourth result.

Example
-------

This is on sandbox, which emulates a monitor rather than calling firmware.
Asking for the version of the calling convention gives 1.2, and the fourteen
registers the earlier form does not have are zero::

    => smc64 80000000
    Res:  0x10002 0x0 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0 0x0 0x0 : 0x0 0x0

Configuration
-------------

The command is only available if CONFIG_CMD_SMC=y, which also provides
:doc:`smc<smc>`. It needs a 64-bit calling convention, so it is built on
CONFIG_ARM64 and on sandbox.

Return value
------------

The return value $? is set to 0 (true) once the call has been made, whatever
the monitor answers, as for :doc:`smc<smc>`. The value is 1 (false) only if
no function ID is given, in which case the command shows its usage message.

See also
--------

* :doc:`smc<smc>` for the earlier form of the call, which most services
  still use
* :doc:`hvc<hvc>` for the same call made to a hypervisor rather than to
  secure firmware
