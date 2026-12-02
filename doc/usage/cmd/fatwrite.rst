.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fatwrite (command)

fatwrite command
================

Synopsis
--------

::

    fatwrite <interface> <dev[:part]> <addr> <filename> <bytes> [<offset>]

Description
-----------

The fatwrite command writes data from memory to a file on a FAT filesystem,
creating the file if it does not already exist. Note that you can use the
:doc:`save command <save>` instead.

The parent directory must exist; fatwrite does not create it. Use
:doc:`fatmkdir<fatmkdir>` for that.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaulting to the first partition, or to the whole
    device where there is no partition table

addr
    memory address to read the data from

filename
    path to the file to write

bytes
    number of bytes to write

offset
    byte position in the file to start writing at, defaulting to 0

addr, bytes and offset are hexadecimal numbers.

The file ends where the write does, whatever it held before: its length
becomes offset plus bytes, so a write which stops short of the old end
discards the rest of the file. An offset beyond the end is refused, since
the file cannot be left with a gap in it, and so is any offset other than 0
for a file which does not exist yet.

Example
-------

This uses a FAT image bound to the sandbox host interface::

    => mw.b 1000000 5a 40
    => fatwrite host 0 1000000 data.bin 40
    64 bytes written in 0 ms
    => fatls host 0
           64   data.bin

    1 file(s), 0 dir(s)

A write which ends before the end of the file leaves it as long as the
write, so the bytes beyond that are lost::

    => fatwrite host 0 1000000 data.bin 8 4
    8 bytes written in 0 ms
    => fatls host 0
           12   data.bin

    1 file(s), 0 dir(s)

An offset past the end is refused rather than leaving a gap::

    => fatwrite host 0 1000000 data.bin 8 20
                fs_write() ** Unable to write file data.bin **

Writing into a directory which does not exist fails, as does writing more
than the filesystem can hold::

    => fatwrite host 0 1000000 nodir/data.bin 40
    nodir: doesn't exist (-2)
                fs_write() ** Unable to write file nodir/data.bin **
    => fatwrite host 0 1000000 big.bin 200000
    Error: no space left: 2097152
    Error: writing contents
                fs_write() ** Unable to write file big.bin **

Configuration
-------------

The fatwrite command is only available if CONFIG_CMD_FAT=y and
CONFIG_FAT_WRITE=y.

Return value
------------

The return value $? is set to 0 (true) if the data was written,
1 (false) otherwise.

See also
--------

* :doc:`fatload<fatload>` for reading the data back into memory
* :doc:`fatls<fatls>` for checking that the file has arrived
* :doc:`fatsize<fatsize>` for finding the resulting file's size
* :doc:`fatmkdir<fatmkdir>` for creating the directory to write into
* :doc:`fatrm<fatrm>` for deleting the file again
* :doc:`save<save>` for the same operation on any supported filesystem
* :doc:`ext4write<ext4write>` for the same operation on an ext4 filesystem
