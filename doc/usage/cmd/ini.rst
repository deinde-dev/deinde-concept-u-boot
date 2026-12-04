.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: ini (command)

ini command
===========

Synopsis
--------

::

    ini section [[file-address] file-size]

Description
-----------

The ini command reads a file in the INI format, which is already in memory,
and copies one section of it into the environment. Each ``name = value`` pair
of that section becomes an environment variable, so a board can be
configured from a text file on a filesystem rather than from a script.

The file is not read from a device: load it first, with
:doc:`load<load>` or one of the other load commands, which also sets
``filesize`` for the command to use.

A line of the file is one of:

* a section heading, ``[name]``, which starts a new section;
* a name and value, separated by ``=`` or ``:``. Space around either is
  dropped, and a value wrapped in double quotes has them removed. A value
  which ends up empty deletes the variable rather than setting it;
* a comment, which starts with ``;`` or ``#`` at the start of the line, or
  with ``;`` after a space anywhere in a line;
* an empty line, which is ignored.

Only the pairs in the section named on the command line are imported, and the
name is matched exactly, so ``[board]`` is not found by ``ini Board``. Pairs
which appear before any heading are in the section whose name is empty. Each
pair imported is reported as it is set.

Parsing does not stop at a malformed line: the command reports the line
number of the first one it found and imports everything else.

A line of the file is read into a 200-byte buffer and anything longer is
truncated. A section name is limited to 50 characters and so is a variable
name.

section
    Name of the section to import. Only the pairs in this section are set.

file-address
    Address the file is held at. Hexadecimal, '0x' prefix optional. Taken
    from the ``loadaddr`` variable if it is left out.

file-size
    Size of the file in bytes. Hexadecimal, '0x' prefix optional. Taken from
    the ``filesize`` variable if it is left out, which is where a load
    command leaves it.

Example
-------

With this file on the host, holding two sections::

    ; settings for the board

    [board]
    model = rev-c
    serial = 0123456789

    [net]
    ipaddr = 192.168.1.60

load it into memory and import the board section::

    => load hostfs - 1000 board.ini
    97 bytes read in 0 ms
    => ini board 1000 $filesize
    ini: Imported model as rev-c
    ini: Imported serial as 0123456789
    => printenv model serial
    model=rev-c
    serial=0123456789

The other section is left alone until it is asked for::

    => ini net 1000 $filesize
    ini: Imported ipaddr as 192.168.1.60

A malformed line is reported by its line number, with the rest of the file
imported as usual. Here the third line of the file has neither ``=`` nor
``:`` in it::

    [board]
    model = rev-c
    this line has no equals sign
    serial = 0123456789

::

    => ini board 1000 $filesize
    ini: Imported model as rev-c
    ini: Imported serial as 0123456789
    => echo $?
    3

Configuration
-------------

The command is only available if CONFIG_CMD_INI=y.

Return value
------------

The return value $? is 0 (true) if the file is parsed with no malformed line
in it. It is the line number of the first malformed line if there is one, and
1 (false) if no section is named, or if the address or the size is neither
given nor in the environment. The command has no options, so a section name
starting with ``-`` is refused and the usage message is shown.

See also
--------

* :doc:`load<load>` for reading the file into memory, which also sets
  ``filesize``
* :doc:`env<env>` for showing and setting the variables the command imports
* :doc:`setenv<setenv>` for setting one variable by hand
* :doc:`strings<strings>` for looking at the text of the file in memory
