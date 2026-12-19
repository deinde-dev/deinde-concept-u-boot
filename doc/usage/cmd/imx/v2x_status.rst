.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: v2x_status (command)

v2x_status command
==================

Synopsis
--------

::

    v2x_status

Description
-----------

The v2x_status command reports the state of the V2X block of an i.MX9 part.
V2X is a second security subsystem beside the EdgeLock Enclave, there to sign
and verify the messages a vehicle sends to other vehicles and to the roadside,
and it has firmware and a power state of its own.

The command takes no arguments. An extra argument is accepted and ignored,
but the command is declared as one which takes no options, so where
CONFIG_CMD_ARG_CHECK is enabled an option such as 'v2x_status -x' shows the
usage message.

It asks the ELE for the V2X state and prints the three values the reply
carries:

V2X state
    what the V2X firmware is doing, a byte

V2X power state
    whether the block is powered, a byte

V2X err code
    the last error the block reported, a 32-bit word

The command does not interpret any of them; the meaning of each value is in
the part's reference manual.

Not every i.MX9 part has the block. On i.MX91 and i.MX93 the command says so
and fails, without asking the ELE anything.

Example
-------

This is an i.MX93 FRDM board, captured from the mx93 board in the lab, where
test/py/tests/test_ele.py runs the command. That part has no V2X block, so
there is nothing to report and $? is 1::

    => v2x_status
    No V2X supported

A part which has the block prints the three values instead. This example is
derived from the code, since no i.MX9 part with a V2X block is in the lab::

    => v2x_status
    V2X state: 0x2
    V2X power state: 0x1
    V2X err code: 0x0

Where the message to the ELE fails, the API below the command reports it and
the command reports it again::

    => v2x_status
    Error: ele_v2x_get_state: ret -110, response 0x29
    get v2x state failed, resp 0x29, ret -110

Configuration
-------------

The command is built on every i.MX9 board: arch/arm/mach-imx/imx9/Makefile
adds misc.o to U-Boot proper without a CONFIG of its own. On the parts
without a V2X block it is still there, and reports that there is nothing to
report.

Return value
------------

The return value $? is 0 (true) when the V2X state has been read, and 1
(false) when the part has no V2X block and when the message to the ELE fails.

Where CONFIG_CMD_ERR_MSG is disabled the command's own messages are left out
and the command framework reports the failure in their place: 'v2x_status:
failed' for a part with no V2X block, which has no error number, and
'v2x_status: failed, err -110' where the message to the ELE fails. The line
the ELE API prints is a plain printf() and appears either way.

See also
--------

* :doc:`ele_info<ele_info>` for the ELE which answers this command, and the
  part's lifecycle
* :doc:`ahab_status<../ahab_status>` for the state of AHAB secure boot, which
  the same ELE implements
