.. SPDX-License-Identifier: GPL-2.0+
.. Copyright 2026 Simon Glass <sjg@chromium.org>

.. index::
   single: automount (command)

automount command
=================

Synopsis
--------

::

    automount [-l]
    automount [-d] <path> <command>
    automount -r <path>

Description
-----------

The automount command attaches a command to a directory in the VFS, which
is run to mount a filesystem there when the directory is first used. This
separates setting up a board from using its filesystems: a device such as
USB storage is only started when one of its files is needed.

The command runs when a path is used which is the directory or is within
it, and nothing is mounted on the directory. Listing the directory above
does not count. While it runs, the ``automount_path`` environment variable
holds the directory, so a command can be written once and used for
several directories. Paths which the command itself uses are not checked
for automounts, so it can use the directory too.

If the command fails, or works but mounts nothing on the directory, this
is reported and the path cannot be used. The command runs again whenever
the directory is used with nothing mounted on it, for example after
``umount``.

Each directory has one command. Giving another replaces it.

With no arguments, or with ``-l``, lists each directory and its command.

-d
    create the directory first, along with any parents which are missing

-r
    remove the command from a directory. Anything it mounted stays
    mounted

path
    absolute or relative path of an existing directory

command
    command to run, which is usually quoted, since it contains spaces.
    Single quotes leave ``$automount_path`` for the command to expand
    when it runs

Example
-------

Mount the first partition of the first USB storage device on
``/mnt/usb`` when it is first used::

    => automount -d /mnt/usb 'usb start && mount usb 0:1 $automount_path'
    => automount
    /mnt/usb             usb start && mount usb 0:1 $automount_path
    => ls /mnt/usb
    starting USB...
    ...
    EFI/       boot/

A command which fails is reported::

    => automount -d /mnt/scratch 'false'
    => ls /mnt/scratch
    automount command 'false' failed
    Cannot list '/mnt/scratch': -19: No such device

Configuration
-------------

The automount command is available when CONFIG_CMD_AUTOMOUNT=y, which
needs CONFIG_VFS_AUTOMOUNT.

Return value
------------

The return value $? is set to 0 (true) if the command was added, removed
or the list shown, 1 (false) otherwise.

See also
--------

* :doc:`mount<mount>` for the commands which an automount usually runs
* :doc:`umount<umount>` for unmounting, after which the command runs
  again when the directory is next used
