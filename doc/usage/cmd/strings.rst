.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: strings (command)

strings command
===============

Synopsis
--------

::

    strings addr [count]

Description
-----------

The strings command displays the text held in memory, in the way the Unix
command of the same name displays the text held in a file. Memory is read as a
series of strings, each ending in a NUL byte, and each is shown on a line of
its own.

The command starts at ``addr`` and stops at the first empty string, which is
the second NUL of a pair. With ``count`` it stops as soon as it reaches
``count`` bytes as well, so the number of bytes shown is at least that count:
a string which begins inside the range is shown in full even where it ends
beyond it. The first string is always shown, whatever the count.

Pressing Enter repeats the command, carrying on from the byte after the last
string shown and covering the same number of bytes again. That makes it a way
of walking through a region a few strings at a time.

Memory which does not hold text produces whatever its bytes happen to spell,
since the command checks nothing: it is the double NUL and the count which
stop it, not the characters in between.

addr
    Address of the first string. Hexadecimal, '0x' prefix optional.

count
    Smallest number of bytes to cover. Hexadecimal, '0x' prefix optional.
    Without it the command stops only at the double NUL.

Example
-------

The environment is a list of NUL-separated strings, so exporting it in binary
form gives something to look at::

    => env export -b 2000 loadaddr ipaddr
    => md.b 2000 20
    00002000: 69 70 61 64 64 72 3d 31 39 32 2e 30 2e 32 2e 31  ipaddr=192.0.2.1
    00002010: 00 6c 6f 61 64 61 64 64 72 3d 30 78 30 00 00 00  .loadaddr=0x0...
    => strings 2000
    ipaddr=192.0.2.1
    loadaddr=0x0

A count stops the listing early. Here 0x11 bytes is just enough for the first
string and its terminator, so the second is left out::

    => strings 2000 11
    ipaddr=192.0.2.1

Configuration
-------------

The command is only available if CONFIG_CMD_STRINGS=y.

Return value
------------

The return value $? is 0 (true) if the strings are shown and 1 (false) if no
address is given, or if an option is given: the command has none, so anything
starting with ``-`` is refused and the usage message is shown.

See also
--------

* :doc:`md<md>` for showing the same memory as a hex dump with the text
  alongside
* :doc:`mw<mw>` for writing bytes into memory, which strings then shows
* :doc:`cat<cat>` for showing the text in a file rather than in memory
* :doc:`env<env>` for the ``env export -b`` form which the example uses
* :doc:`ini<ini>` for reading name/value pairs out of a text file in memory
