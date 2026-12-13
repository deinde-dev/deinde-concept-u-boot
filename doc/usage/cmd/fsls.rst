.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsls (command)

fsls command
============

Synopsis
--------

::

    fsls [directory]

Description
-----------

The fsls command lists a directory of the JFFS2 or CRAMFS image in the current
MTD partition. There is no argument for a device: the partition is chosen with
:doc:`mtdparts<mtdparts>` and :doc:`chpart<chpart>`, and the command reports on
whichever one is current.

directory
    path of the directory to list, defaults to '/'. Leading slashes are
    ignored, so 'boot' and '/boot' name the same directory.

Each entry is shown on a line of its own: the mode in the usual ls form, the
size in bytes, the modification time and the name. The target of a symbolic
link follows the name after an arrow. Entries come in the order the image
holds them rather than by name, and no totals are printed.

The first command to use the partition scans it, which is what the dots are;
the result is kept, so a later command does not scan it again.

A path which names a file rather than a directory lists nothing and still
succeeds, as does an empty directory.

Example
-------

This is on sandbox, whose emulated NAND chip holds a JFFS2 image with a single
file in it::

    => setenv mtdids nand0=nand0
    => setenv mtdparts mtdparts=nand0:0x2000@0x3fe000(jffs2)
    => fsls
    Scanning JFFS2 FS: . done.
     -rw-r--r--       14 Thu Sep 04 22:17:36 2025 hello

The root is the default, so ``fsls /`` shows the same listing, without the
scan since the image has already been read.

A path which is not in the image names the part of it which could not be
found::

    => fsls /nosuch
    find_inode failed for name=nosuch
    ls: Failed to scan jffs2 file structure
    => echo $?
    1

Configuration
-------------

The command is only available if CONFIG_CMD_JFFS2=y. CONFIG_CMD_CRAMFS=y adds
the handling of a CRAMFS image in the same partition.

Return value
------------

The return value $? is 0 (true) if the directory is listed, even where it
holds nothing. It is 1 (false) if no partition is set up or the path is not in
the image. A command line with more than one path shows the usage message
instead, as does one with an option, since the command has none.

See also
--------

* :doc:`fsload<fsload>` for reading one of the listed files
* :doc:`fsinfo<fsinfo>` for the compression statistics of the same image
* :doc:`mtdparts<mtdparts>` for setting up the partition to read
* :doc:`chpart<chpart>` for choosing which of its partitions is current
* :doc:`ls<ls>` for listing a directory on a filesystem held on a block
  device
* :doc:`ubifsls<ubifsls>` for the same operation on a UBIFS volume, which is
  also held on an MTD device
