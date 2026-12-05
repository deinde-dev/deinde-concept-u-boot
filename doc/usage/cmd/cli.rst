.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cli (command)

cli command
===========

Synopsis
--------

::

    cli get
    cli set <parser>

Description
-----------

The cli command permits getting and changing the current parser at runtime.

parser
    name of the parser to use, either *old* or *modern*

cli get
~~~~~~~

It shows the current value of the parser used by the CLI.

cli set
~~~~~~~

It permits setting the value of the parser used by the CLI. Both values are
always available, since the command is only built where both parsers are.

Changing the parser starts a fresh command loop with it, so the command does
not return: the rest of the line it appears on, and the rest of any script it
is run from, are dropped.

The old parser is the one in use at boot, so a session which wants the modern
one must ask for it.

Examples
--------

Get the current parser::

    => cli get
    old

Change the current parser::

    => cli get
    old
    => cli set modern
    => cli get
    modern
    => cli set old
    => cli get
    old

Trying to set the current parser to an unknown value::

    => cli set foo
    Bad value for parser name: foo
    cli - cli

    Usage:
    cli get - print current cli
    cli set - set the current cli, possible values are: old, modern

Configuration
-------------

The command is only available if CONFIG_HUSH_SELECTABLE=y, which follows from
building both parsers, with CONFIG_HUSH_OLD_PARSER=y and
CONFIG_HUSH_MODERN_PARSER=y.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds, and to 1
(false) if the name given to 'cli set' is not one of the two parsers.

Since a successful 'cli set' never returns, $? cannot be read after it.

See also
--------

* :doc:`for<for>` for a loop, whose syntax comes from the parser in use
* :doc:`if<if>` for a conditional, which is parsed in the same way
* :doc:`showvar<showvar>` for the shell variables which the old parser keeps
