.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: cat (command)

cat command
===========

Synopsis
--------

With the virtual filesystem (CONFIG_VFS)::

    cat <path>

Without it::

    cat <interface> <dev[:part]> <file>

Description
-----------

The cat command prints the contents of a file to standard output. It adds
nothing to what the file holds, so a file which does not end in a newline
leaves the next prompt part-way along the line.

With CONFIG_VFS the file is named by its path and is read a chunk at a
time, so a file of any size can be printed without room being found for
all of it at once. The filesystem holding the file must be mounted first,
with the mount command.

path
    path of the file in the VFS, e.g. ``/host/README``

Without CONFIG_VFS the device holding the file is named as well, the file
is read into memory in one piece and the amount of free memory therefore
limits its size.

interface
    interface of the device holding the file, e.g. ``mmc``

dev[:part]
    device number, with an optional partition number

file
    path of the file within that partition, e.g. ``boot/vmlinuz``

Example
-------

This prints a file of the host filesystem on sandbox, where ``hostfs`` is
the filesystem which reaches it::

    => mount hostfs /host
    => cat /host/.gitattributes
    # Declare files that always have LF line endings on checkout
    * text eol=lf
    # Denote all files that are truly binary and should not be modified
    *.bin binary
    *.bmp binary
    *.ttf binary
    *.gz binary
    *.png binary

A path with no file at it reports the error::

    => cat /host/nofile
    Error: -2: No such file or directory

Without the VFS the same file is named by its device. The sandbox
interface takes no device number, so it is given as ``-``::

    => cat sandbox - .gitattributes
    # Declare files that always have LF line endings on checkout
    * text eol=lf
    ...

Configuration
-------------

The command is available when CONFIG_CMD_CAT=y. CONFIG_VFS chooses which
of the two forms above it takes.

Return value
------------

The return value $? is 0 (true) if the file is printed, 1 (false) if it
cannot be opened or read.

See also
--------

* :doc:`xxd<xxd>` for printing a file as a hexdump rather than as text
* :doc:`load<load>` for reading a file into memory instead of printing it
* :doc:`ls<ls>` for listing the files which can be printed
* :doc:`size<size>` for the size of a file without reading it
* :doc:`mount<mount>` for making a filesystem available to the VFS form
* :doc:`strings<strings>` for showing the text in memory rather than in a file
