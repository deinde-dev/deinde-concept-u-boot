.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2026 Simon Glass <sjg@chromium.org>

.. index::
   single: basename (command)

basename command
================

Synopsis
--------

::

    basename <path> [<var>]

Description
-----------

The basename command shows the last component of a path, or puts it in an
environment variable. Any ``/`` characters at the end of the path are
ignored, so the last component of ``/a/b/`` is ``b``. The command only
works on the text of the path, so the path need not exist.

path
    path to use

var
    name of an environment variable to set, rather than showing the result

Example
-------

::

    => basename /mnt/boot/vmlinuz
    vmlinuz
    => basename /mnt/boot/ name
    => echo $name
    boot

Configuration
-------------

The basename command is available when CONFIG_CMD_VFS_EXTRA=y.

Return value
------------

The return value $? is set to 0 (true), or 1 (false) if the variable cannot
be set.

See also
--------

* :doc:`dirname<dirname>` for the directory part of a path
* :doc:`ls<ls>` for listing a directory
