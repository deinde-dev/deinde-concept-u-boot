.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2026 Simon Glass <sjg@chromium.org>

.. index::
   single: dirname (command)

dirname command
===============

Synopsis
--------

::

    dirname <path> [<var>]

Description
-----------

The dirname command shows a path without its last component, or puts that
in an environment variable. Any ``/`` characters at the end of the path are
ignored, so the directory part of ``/a/b/`` is ``/a``. A path with no
directory gives ``.``, the current directory, and the root ``/`` gives
itself. The command only works on the text of the path, so the path need
not exist.

path
    path to use

var
    name of an environment variable to set, rather than showing the result

Example
-------

::

    => dirname /mnt/boot/vmlinuz
    /mnt/boot
    => dirname vmlinuz
    .
    => dirname /mnt/boot/vmlinuz dir
    => echo $dir
    /mnt/boot

Configuration
-------------

The dirname command is available when CONFIG_CMD_VFS_EXTRA=y.

Return value
------------

The return value $? is set to 0 (true), or 1 (false) if the variable cannot
be set.

See also
--------

* :doc:`basename<basename>` for the last component of a path
* :doc:`ls<ls>` for listing a directory
