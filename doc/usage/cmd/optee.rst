.. SPDX-License-Identifier: GPL-2.0

.. index::
   single: optee (command)

optee command
=============

Synopsis
--------

::

    optee hello [<value>]

Description
-----------

This is an OP-TEE sanity test which invokes the "Hello World"
Trusted Application (TA). The TA does two things:

- it prints debug and information messages to the secure console, if
  logging is enabled
- it increments the integer value passed as a parameter and returns it

value
	Value that the TA is expected to increment and return, in hex. The
	default value is 0.

To enable the OP-TEE Hello World example please refer to
https://optee.readthedocs.io/en/latest/building/gits/optee_examples/optee_examples.html

Examples
--------

This shows the command on a board with OP-TEE and the example TA, the lines
from the secure console being the TA's own::

	==> optee hello
	D/TA:  TA_CreateEntryPoint:39 has been called
	I/TA: Hello World!
	Value before: 0x0
	Calling TA
	D/TA:  inc_value:105 has been called
	I/TA: Got value: 0 from NW
	I/TA: Increase value to: 1
	Value after: 0x1
	I/TA: Goodbye!
	D/TA:  TA_DestroyEntryPoint:50 has been called

	==> optee hello 74
	D/TA:  TA_CreateEntryPoint:39 has been called
	I/TA: Hello World!
	Value before: 0x74
	Calling TA
	D/TA:  inc_value:105 has been called
	I/TA: Got value: 116 from NW
	I/TA: Increase value to: 117
	Value after: 0x75
	I/TA: Goodbye!
	D/TA:  TA_DestroyEntryPoint:50 has been called

On sandbox the TA is emulated, so it has no console of its own and only the
command's own output appears::

	=> optee hello 5
	Value before: 0x5
	Calling TA
	Value after: 0x6

Configuration
-------------

The command is only available if CONFIG_CMD_OPTEE=y, which needs either
CONFIG_OPTEE=y for a real Trusted OS or CONFIG_SANDBOX_TEE=y for the
sandbox emulation.

On sandbox the "Hello World" TA itself is provided by
CONFIG_OPTEE_TA_HELLO_WORLD=y, without which the command reports
'Cannot find TA'.

Return value
------------

The return value $? is set to 0 (true) if the TA was invoked and returned a
value. If no TEE device is present, the session cannot be opened or the TA
reports an error, the return value $? is set to 1 (false).

See also
--------

* :doc:`scp03<scp03>` for bringing up the secure channel between the
  processor and a secure element, which is another Trusted Application
* :doc:`avb<avb>` for Android Verified Boot, whose rollback indexes live in
  storage which a Trusted Application protects
* :doc:`optee_rpmb<optee_rpmb>` for the persistent values which a Trusted
  Application keeps in the RPMB partition of an eMMC device
