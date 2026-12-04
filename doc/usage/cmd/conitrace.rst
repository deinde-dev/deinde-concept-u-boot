.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: conitrace (command)

conitrace command
=================

Synopsis
--------

::

    conitrace

Description
-----------

The conitrace command is used to test the correct function of the console input
driver. It is especially valuable for checking the support for special keys like
<F1> or <POS1>.

Any input already waiting when the command starts is dropped, so that the
trace shows only what is typed in response to the prompt.

To display escape sequences on a single line the output only advances to the
next line after detecting a pause of a few milliseconds.

The output is hexadecimal.

Typing *x* or *X* ends the command, but only as the first key of a sequence.
One arriving within a few milliseconds of the previous key is part of an escape
sequence, so it is shown as a code like any other.

Examples
--------

Entering keys <B><SHIFT-B><CTRL-B><X>

::

    => conitrace
    Waiting for your input
    To terminate type 'x'
    62
    42
    02
    =>

Entering keys <F1><POS1><DEL><BACKSPACE><X>

::

    => conitrace
    Waiting for your input
    To terminate type 'x'
    1b 4f 50
    1b 5b 48
    1b 5b 33 7e
    7f
    =>

Configuration
-------------

The conitrace command is only available if CONFIG_CMD_CONITRACE=y.

Return value
------------

The return value $? is 0 (true) when the command ends. It has no options, so
an argument starting with ``-`` is refused and the usage message is shown.

See also
--------

* :doc:`coninfo<coninfo>` for the console devices the input can come from
* :doc:`cls<cls>` for clearing the screen after a long trace
* :doc:`terminal<terminal>` for talking to a serial port rather than tracing
  the console
