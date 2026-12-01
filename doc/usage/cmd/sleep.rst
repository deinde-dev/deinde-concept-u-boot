.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2023, Heinrich Schuchardt <heinrich.schuchardt@canonical.com>

.. index::
   single: sleep (command)

sleep command
=============

Synopsis
--------

::

    sleep <delay>

Description
-----------

The *sleep* command waits for *delay* seconds. It can be interrupted by
CTRL+C.

delay
   delay in seconds. The value is decimal and can be fractional. The
   fractional part is read down to a thousandth of a second; any further
   digits are ignored.

A delay which is not a number counts as no delay at all, so the command
returns at once. The same goes for a fractional part which is not a number,
in which case the whole number of seconds is still waited for.

Example
-------

The current date and time are shown before and after sleeping for 3.2
seconds:

::

    => date; sleep 3.2; date
    Date: 2023-01-21 (Saturday)    Time: 16:02:41
    Date: 2023-01-21 (Saturday)    Time: 16:02:44
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_SLEEP=y.

Return value
------------

The return value $? is 0 (true) if the command completes.
The return value is 1 (false) if the command is interrupted by CTRL+C, or
if no delay is given, in which case the command shows its usage message.

See also
--------

* :doc:`pause<pause>` for waiting until the user presses a key rather than
  for a fixed time
* :doc:`spawn<spawn>` for background jobs, which run while this command
  waits
* :doc:`wait<wait>` for waiting until the background jobs have finished
* :doc:`time<time>` for timing a command, which this command is handy for
  checking
