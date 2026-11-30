.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: exit (command)

exit command
============

Synopsis
--------

::

    exit [<value>]

Description
-----------

The exit command terminates a script started via the run or source command.
If scripts are nested, only the innermost script is left.

value
    value to leave in $? when the script finishes, 0 if not given. It is read
    as an ordinary U-Boot number, so '0x10' gives 16, and anything which is
    not a number, a negative value included, gives 0.

Example
-------

This shows that only the innermost script is left::

    => env set inner 'echo entry inner; exit; echo inner done'
    => env set outer 'echo entry outer; run inner; echo outer done'
    => run outer
    entry outer
    entry inner
    outer done
    =>

This shows the value arriving in $? once the script has finished::

    => env set script 'echo working; exit 3; echo not reached'
    => run script
    working
    => echo $?
    3

When executed outside a script a warning is written. Following commands are not
executed.

::

    => echo first; exit; echo last
    first
    exit not allowed from main input shell.
    =>

Configuration
-------------

The command is only available if CONFIG_HUSH_PARSER=y.

Return value
------------

The return value $? is the value given to the command, or 0 if none was given
or the value is not a number.

See also
--------

* :doc:`run<run>` for running a script held in an environment variable
* :doc:`source<source>` for running a script held in an image
