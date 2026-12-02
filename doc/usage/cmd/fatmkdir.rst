.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fatmkdir (command)

fatmkdir command
================

Synopsis
--------

::

    fatmkdir <interface> <dev[:part]> <directory>

Description
-----------

The fatmkdir command creates a directory on a FAT filesystem. Nothing is
printed on success. Note that you can use the :doc:`mkdir command <mkdir>`
instead.

Only one level is created at a time, so every component of the path except
the last must already exist.

The path is taken from the root of the filesystem, whether or not it starts
with a slash, and a trailing slash is ignored. FAT reserves the characters
``<>:"/\|?*`` and drops a trailing period, so a path ending in ``docs.``
creates a directory called docs.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaulting to the first partition, or to the whole
    device where there is no partition table

directory
    path to the directory to create

Example
-------

This uses a FAT image bound to the sandbox host interface. The new directory
is listed with a trailing slash, and starts out holding only the . and ..
entries::

    => fatmkdir host 0 docs
    => fatls host 0
                docs/

    0 file(s), 1 dir(s)

    => fatwrite host 0 1000000 docs/note.bin 10
    16 bytes written in 0 ms
    => fatls host 0 docs
                ./
                ../
           16   note.bin

    1 file(s), 2 dir(s)

Creating a directory which is already there fails::

    => fatmkdir host 0 docs
    docs: already exists
                do_mkdir() ** Unable to create a directory "docs" **

So does naming a parent which is not there, since only one level is created
at a time::

    => fatmkdir host 0 a/b
    a: doesn't exist (-2)
                do_mkdir() ** Unable to create a directory "a/b" **

Configuration
-------------

The fatmkdir command is only available if CONFIG_CMD_FAT=y and
CONFIG_FAT_WRITE=y.

Return value
------------

The return value $? is set to 0 (true) if the directory was created,
1 (false) otherwise.

A command line which cannot be acted on at all, such as one with no
directory or with more arguments than the command takes, shows the usage
message instead.

See also
--------

* :doc:`fatwrite<fatwrite>` for writing files into the new directory
* :doc:`fatrm<fatrm>` for removing the directory again once it is empty
* :doc:`mkdir<mkdir>` for the same operation on any supported filesystem
* :doc:`fatinfo<fatinfo>` for showing which filesystem is on the device
* :doc:`fatls<fatls>` for listing the contents of a directory
