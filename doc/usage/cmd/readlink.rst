.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2026 Simon Glass <sjg@chromium.org>

.. index::
   single: readlink (command)

readlink command
================

Synopsis
--------

::

    readlink <path> [<var>]

Description
-----------

The readlink command shows the target of a symbolic link in the VFS, or
puts it in an environment variable. The target is shown as it is stored in
the link, without following it, so a relative target stays relative.

path
    absolute or relative path of the symbolic link

var
    name of an environment variable to set to the target, rather than
    showing it

Example
-------

::

    => ln testfile.txt /mnt/link
    => readlink /mnt/link
    testfile.txt
    => readlink /mnt/link target
    => echo $target
    testfile.txt

Configuration
-------------

The readlink command is available when CONFIG_CMD_VFS_EXTRA=y. The filesystem
must support reading symbolic links.

Return value
------------

The return value $? is set to 0 (true) if the link was read, 1 (false) if
the path is not a symbolic link or cannot be read.

See also
--------

* :doc:`ln<ln>` for creating a symbolic link
* :doc:`ls<ls>` for showing the targets of the links in a directory
* :doc:`stat<stat>` for the other details of a link
