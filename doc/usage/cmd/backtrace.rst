.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: backtrace (command)

backtrace command
=================

Synopsis
--------

::

    backtrace

Description
-----------

The *backtrace* command prints a backtrace of the current call stack. This can
be useful for debugging to see how a particular code path was reached.

The output starts with the number of addresses in the stack, then shows each
stack frame with the function name, source file, and line number (when debug
information is available). This includes static functions. A frame whose
symbol cannot be found is shown as a bare address.

The command takes no arguments and shows its usage message if it is given one.

Example
-------

This shows the stack for a command given on sandbox's command line, with the
deepest frames left out::

    => backtrace
    backtrace: 16 addresses
      backtrace_show() at lib/backtrace.c:34
      do_backtrace() at cmd/backtrace.c:18
      cmd_invoke_rep() at common/command.c:578
      cmd_process() at common/command.c:724
      run_list_real() at common/cli_hush.c:1869
      parse_stream_outer() at common/cli_hush.c:3208
      parse_string_outer() at common/cli_hush.c:3258
      run_command_list() at common/cli.c:149
      sandbox_run_cmdline() at arch/sandbox/cpu/start.c:154
      _event_notify() at common/event.c:189
      board_init_r() at common/board_r.c:541
      ...

The frames below the command itself show how it is reached, so typing it at
the prompt gives the command-line interpreter's own path instead of the
start-up one shown here.

Configuration
-------------

The command is only available if CONFIG_CMD_BACKTRACE=y, which needs
CONFIG_BACKTRACE=y. Currently this is only available on sandbox.

The sandbox implementation uses libbacktrace (bundled with GCC) to provide
detailed symbol information including function names, source files, and line
numbers.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. If the
backtrace cannot be obtained, the return value $? is set to 1 (false).

See also
--------

* :doc:`trace<trace>` for recording every function call, rather than the
  stack at one moment
* :doc:`malloc<malloc>` for the heap checker, which notes a condensed
  backtrace of the caller for each allocation
* :doc:`exception<exception>` for causing a fault deliberately
* :doc:`kgdb<kgdb>` for the same stack read by a debugger, which can also
  walk it
