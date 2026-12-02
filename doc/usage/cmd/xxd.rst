.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: xxd (command)

xxd command
===========

Synopsis
--------

::

    xxd <interface> <dev[:part]> <file>

Description
-----------

The xxd command prints the contents of a file as a hexdump. Each line
shows the offset within the file, then up to 16 bytes in hex, then the
same bytes as text, with a full stop in place of each byte which is not
printable.

The file is read into memory in one piece, so the amount of free memory
limits the size of file which can be shown.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaults to 1

file
    path to file

Example
-------

Here is the output for an 18-byte file holding some text and then the
bytes 0 to 5:

::

    => xxd mmc 0:1 hello
    00000000: 68 65 6c 6c 6f 20 77 6f 72 6c 64 0a 00 01 02 03  hello world.....
    00000010: 04 05                                            ..
    =>

A file which is not there is reported, with the device it was looked for
on:

::

    => xxd mmc 0:1 nofile
    File does not exist: ifname=mmc dev=0:1 file=nofile

Configuration
-------------

The xxd command is only available if CONFIG_CMD_XXD=y.

Return value
------------

The return value $? is 0 (true) if the file is shown, 1 (false) if the
interface or device is not there, the file does not exist or there is not
enough free memory to hold it.

See also
--------

* :doc:`cat<cat>` for printing a file as text rather than as a hexdump
* :doc:`md<md>` for dumping memory in the same layout
* :doc:`load<load>` for reading a file into memory instead of showing it
