.. SPDX-License-Identifier: GPL-2.0-or-later:

.. index::
   single: pause (command)

pause command
=============

Synopsis
--------

::

    pause [prompt]


Description
-----------

The pause command delays execution waiting for any user input.

It can accept a single parameter to change the prompt message.

The prompt is shown without a trailing newline, so that it sticks to the
bottom of the screen. The newline is written once a key arrives.

Examples
--------

Using with the default prompt:

::

    => pause
    Press any key to continue...


Using with a custom prompt:

::

    => pause 'Prompt for pause...'
    Prompt for pause...

Note that complex prompts require proper quoting:

::

    => pause Prompt for pause...
    pause - delay until user input

    Usage:
    pause [prompt] - Wait until users presses any key. [prompt] can be used to customize the message.

Configuration
-------------

The command is only available if CONFIG_CMD_PAUSE=y.

Return value
------------

The return value $? is 0 (true) if a key is pressed. It is 1 (false) if
more than one argument is given, in which case the command shows its usage
message instead of waiting.

See also
--------

* :doc:`askenv<askenv>` for prompting the user for a value rather than for
  a single key
* :doc:`sleep<sleep>` for waiting a fixed time rather than for a key
