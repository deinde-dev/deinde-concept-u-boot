.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: fsinfo (command)

fsinfo command
==============

Synopsis
--------

::

    fsinfo <interface> <dev[:part]>     # CONFIG_CMD_FSINFO
    fsinfo                              # CONFIG_CMD_JFFS2

Description
-----------

Two different commands are called fsinfo and a build has at most one of them,
since CMD_FSINFO depends on CMD_JFFS2 being off. Which one is present decides
what the command does and what arguments it takes.

Block-device filesystems
~~~~~~~~~~~~~~~~~~~~~~~~

With CONFIG_CMD_FSINFO=y the command displays filesystem statistics for a
partition including block size, total blocks, used blocks, and free blocks.
Both raw byte counts and human-readable sizes are shown. The used count is
what is left once the free blocks are taken off the total, so the two always
add up to it.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number, defaults to 1

Few filesystems keep these counts, since a reader does not need them: the
ext4l driver does, and so does the sandbox filesystem, which reports on the
host filesystem holding the current directory. Anything else makes the
command say that the information is not supported.

JFFS2 filesystems
~~~~~~~~~~~~~~~~~

With CONFIG_CMD_JFFS2=y the command instead reports on the JFFS2 image in the
current MTD partition, which is set with :doc:`mtdparts<mtdparts>` and
:doc:`chpart<chpart>` rather than named on the command line. It takes no
arguments.

The command scans the partition, which is what the dots are, and then prints
the number of fragments stored with each compression method, along with the
total number of bytes they take on the device and the number they expand to.
A fragment is the data of one inode, so a file written in one go contributes
one fragment. The image is scanned once and the result kept, so a later
command does not scan it again.

The same command also reports on a CRAMFS image, which is checked for first:
the type it found is the first thing it prints.

Example
-------

This is on sandbox, whose emulated NAND chip holds a JFFS2 image with a single
file in it::

    => setenv mtdids nand0=nand0
    => setenv mtdparts mtdparts=nand0:0x2000@0x3fe000(jffs2)
    => fsinfo
    ### filesystem type is JFFS2
    Scanning JFFS2 FS: . done.
    Compression: NONE
            frag count: 1
            compressed sum: 14
            uncompressed sum: 14
    Compression: ZERO
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0
    Compression: RTIME
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0
    Compression: RUBINMIPS
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0
    Compression: COPY
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0
    Compression: DYNRUBIN
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0
    Compression: ZLIB
            frag count: 0
            compressed sum: 0
            uncompressed sum: 0

The file holds 14 bytes and was written uncompressed, so NONE has the one
fragment and the two sums are both its length. A ZLIB line appears for every
build; an LZO one only where CONFIG_JFFS2_LZO=y.

With CONFIG_CMD_FSINFO=y instead, the command takes a filesystem. This is
the sandbox filesystem, whose figures are those of the host, so a run on
another machine shows different ones::

    => fsinfo sandbox 0
    Block size: 4096 bytes
    Total blocks: 902817670 (3697941176320 bytes, 3.4 TiB)
    Used blocks: 729319995 (2987294699520 bytes, 2.7 TiB)
    Free blocks: 173497675 (710646476800 bytes, 661.8 GiB)

The sandbox filesystem ignores the device, so the 0 above could be anything.
On a real board the interface and device pick out the partition to report
on, as in 'fsinfo mmc 0:1'.

Configuration
-------------

The block-device form is available if CONFIG_CMD_FSINFO=y, which needs
CONFIG_CMD_FS_LEGACY=y for the command itself and CONFIG_CMD_JFFS2=n. The
JFFS2 form is available if CONFIG_CMD_JFFS2=y.

Return value
------------

The return value $? is set to 0 (true) if the command succeeded and to 1
(false) otherwise. The block-device form displays an error message if the
filesystem does not support statfs. The JFFS2 form fails if no partition is
set up, and shows the usage message if given an argument, since it has none.

See also
--------

* :doc:`df<df>` for the same counts of a filesystem mounted by the virtual
  filesystem, which is the form a build with CONFIG_VFS=y has
* :doc:`fstype<fstype>` for the type of the filesystem these counts describe
* :doc:`fstypes<fstypes>` for the filesystem types this build can read
* :doc:`fsls<fsls>` for listing a directory of the image the JFFS2 form
  reports on
* :doc:`fsload<fsload>` for reading a file out of that image
* :doc:`ls<ls>` for listing a directory on the filesystem
* :doc:`mtdparts<mtdparts>` for setting up the partition the JFFS2 form
  reports on
