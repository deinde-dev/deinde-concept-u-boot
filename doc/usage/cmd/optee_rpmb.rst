.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: optee_rpmb (command)

optee_rpmb command
==================

Synopsis
--------

::

    optee_rpmb read_pvalue <name> [<varname>]
    optee_rpmb read_pvalue <name> [<size>]
    optee_rpmb write_pvalue <name> <value>

Description
-----------

The optee_rpmb command reads and writes the persistent values which OP-TEE
keeps in the Replay Protected Memory Block (RPMB) partition of an eMMC
device. The partition is written by the eMMC itself using a key which only
the Trusted OS knows, so a value stored there survives a reset and cannot be
changed from the normal world except through OP-TEE.

The values belong to the Android Verified Boot Trusted Application, which
stores them as named objects, so each one is identified by a name rather
than by an address or a slot number. Android Verified Boot uses them for
such things as the device serial number and the lock state.

read_pvalue
    Read the value named <name> and show it. The value is shown as text, so
    a value holding anything other than a printable string is of little use
    here.

write_pvalue
    Write <value> to the value named <name>, creating it if it does not
    exist. The terminating null byte is written too, which is why the size
    reported is one more than the length of the text.

name
    Name of the persistent value

value
    Text to write, with its terminating null byte

varname
    Environment variable to set to the value which is read, instead of
    showing it

size
    Size hint, in decimal, kept for compatibility with an older version of
    this command. The command starts with a buffer of this many bytes and
    asks again with the right size if the value does not fit, so the hint
    affects nothing but the number of requests. A third argument which
    starts with a digit is taken as a size hint; anything else is taken as
    an environment-variable name.

Example
-------

This shows writing a value, reading it back, then reading it into an
environment variable, on sandbox, whose Trusted Application is emulated::

    => optee_rpmb write_pvalue serial 0123456789
    Wrote 11 bytes
    => optee_rpmb read_pvalue serial
    Read 11 bytes, value = 0123456789
    => optee_rpmb read_pvalue serial board_serial
    => printenv board_serial
    board_serial=0123456789

A value which has never been written is reported as a failure::

    => optee_rpmb read_pvalue missing
    Failed to read persistent value
    => echo $?
    1

Configuration
-------------

The command is only available if CONFIG_CMD_OPTEE_RPMB=y, which needs either
CONFIG_SUPPORT_EMMC_RPMB=y and CONFIG_OPTEE=y for a real Trusted OS and
eMMC, or CONFIG_SANDBOX_TEE=y for the sandbox emulation. The emulation keeps
the values in memory, so they last only as long as U-Boot is running.

Return value
------------

The return value $? is set to 0 (true) if the value is read or written. If
there is no TEE device, the session with the Trusted Application cannot be
opened, the value does not exist or the Trusted Application reports an error,
the return value $? is set to 1 (false).

See also
--------

* :doc:`optee<optee>` for the sanity test which checks that a Trusted
  Application can be reached at all
* :doc:`avb<avb>` for the Android Verified Boot commands, whose Trusted
  Application owns these values
* :doc:`mmc<mmc>` for the eMMC device holding the RPMB partition these
  values are stored in
