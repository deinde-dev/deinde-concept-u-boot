.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsload (command)

fsload command
==============

Synopsis
--------

::

    fsload [filename]
    fsload <addr> <filename>

Description
-----------

The fsload command loads a file from the JFFS2 or CRAMFS image in the current
MTD partition into memory. There is no argument for a device: the partition is
chosen with :doc:`mtdparts<mtdparts>` and :doc:`chpart<chpart>`, and the
command reads whichever one is current.

addr
    address to load the file to. It also becomes the default address for the
    next load command, as with :doc:`load<load>`.

filename
    path of the file to read. Leading slashes are ignored. Where it is left
    out, the command reads the file named by the *bootfile* environment
    variable, or 'uImage' where that is not set either.

Note that a single argument is the filename, not the address: an address is
only recognised in the two-argument form. Where no address is given, the file
goes to the default load address, which is the last one a load command was
given, or CONFIG_SYS_LOAD_ADDR at the start.

The command prints the type of image it found, the name and the address before
it starts, and the number of bytes on success. It also sets the *filesize*
environment variable to that number, in hex, as the other load commands do.

The first command to use the partition scans it, which is what the dots are;
the result is kept, so a later command does not scan it again.

Example
-------

This is on sandbox, whose emulated NAND chip holds a JFFS2 image with a single
file in it::

    => setenv mtdids nand0=nand0
    => setenv mtdparts mtdparts=nand0:0x2000@0x3fe000(jffs2)
    => fsload 1100000 hello
    ### JFFS2 loading 'hello' to 0x1100000
    Scanning JFFS2 FS: . done.
    ### JFFS2 load complete: 14 bytes loaded to 0x1100000
    => echo $filesize
    e
    => md.b 1100000 10
    01100000: 48 65 6c 6c 6f 2c 20 4a 46 46 53 32 21 0a 00 00  Hello, JFFS2!...

A file which is not in the image names the part of the path which could not be
found, and the error code in the message is the size that was loaded::

    => fsload 1100000 nosuch
    ### JFFS2 loading 'nosuch' to 0x1100000
    find_inode failed for name=nosuch
    load: Failed to find inode
    ### JFFS2 LOAD ERROR<0> for nosuch!
    => echo $?
    1

Configuration
-------------

The command is only available if CONFIG_CMD_JFFS2=y. CONFIG_CMD_CRAMFS=y adds
the handling of a CRAMFS image in the same partition.

Return value
------------

The return value $? is 0 (true) if the file was loaded and 1 (false) if no
partition is set up or the file is not in the image. A command line with more
than two arguments shows the usage message instead, as does one with an
option, since the command has none.

See also
--------

* :doc:`fsls<fsls>` for finding out what the image holds
* :doc:`fsinfo<fsinfo>` for the compression statistics of the same image
* :doc:`mtdparts<mtdparts>` for setting up the partition to read
* :doc:`chpart<chpart>` for choosing which of its partitions is current
* :doc:`load<load>` for loading a file from a filesystem held on a block
  device
* :doc:`ubifsload<ubifsload>` for the same operation on a UBIFS volume, which
  is also held on an MTD device
