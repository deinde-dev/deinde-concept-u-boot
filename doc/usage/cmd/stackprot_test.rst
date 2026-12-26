.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: stackprot_test (command)

stackprot_test command
======================

Synopsis
--------

::

    stackprot_test

Description
-----------

The stackprot_test command deliberately overruns a buffer on the stack, so
that the stack protector built into U-Boot by CONFIG_STACKPROTECTOR notices
the damage and stops the board. It is a way of checking that the protection
is in place and that its report reaches the console, on a board where the
compiler support is new or has just been turned on.

The command writes 512 bytes into a 128-byte buffer, which overwrites the
canary the compiler puts between that buffer and the return address. The
check happens as the function returns, so the line the command itself prints
appears first and the report follows it.

Collection of malloc() backtraces is turned off before the stack is
corrupted, since a backtrace walked from a damaged stack would crash before
the protector could report anything.

The board does not carry on afterwards: __stack_chk_fail() calls panic(),
which shows where the damaged frame would have returned to and then asks for
a reset. Nothing after the command in a script runs, so the command is only
useful on its own.

The command takes no arguments and no options.

Example
-------

This runs the command on sandbox::

    => stackprot_test
    We have smashed our stack as this should not exceed 128: sizeof(a) = 513
    Stack smashing detected in function:
    000056f62f62a921 relocated from 000000000016a921
    ### ERROR ### Please RESET the board ###

The address is shown twice: first where the code sits now and then, after
*relocated from*, where it sits in the ELF file, so that it can be looked up
in the map file of the build. On sandbox the two differ by the address the
binary is loaded at.

Configuration
-------------

The command is only available if CONFIG_CMD_STACKPROTECTOR_TEST=y, which
needs CONFIG_STACKPROTECTOR=y and CONFIG_SYS_MALLOC_LEGACY=n.

Return value
------------

The command never returns, so $? is never set. Passing an argument or an
option shows the usage message instead, with a return value of 1 (false),
and the stack is left alone.

See also
--------

* :doc:`panic<panic>` for stopping the board on purpose without damaging the
  stack
* :doc:`exception<exception>` for provoking a processor exception instead
* :doc:`reset<reset>` for the restart which the report asks for
* :doc:`bdinfo<bdinfo>` for the stack pointer and the other addresses the
  board is using
