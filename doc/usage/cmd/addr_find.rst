.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: addr_find (command)

addr_find command
=================

Synopsis
--------

::

    addr_find <interface> [<dev[:part]> [<filename>]]

Description
-----------

The addr_find command is used to find a consecutive region of memory
sufficiently large to hold a file, ensuring that the memory is not currently in
use for another file, etc.

If successful, 'loadaddr' is set to the located address. The address is
aligned to 2MB and the region is reserved, so a later call finds a different
region, leaving the file room where it is.

Nothing is read from the file: only its size is used. No other variable is
set, so the size must be obtained with the *size* command where it is needed.

interface
    interface for accessing the block device (mmc, sata, scsi, usb, ....)

dev
    device number

part
    partition number. With no partition given, partition 1 is used, or the
    whole device if it has no partition table. A partition of 0 means the
    whole device and *auto* means the first bootable partition.

filename
    path to file, defaults to environment variable 'bootfile'

Example
-------

This shows obtaining an address suitable for a file on an mmc disk::

    => ls mmc 1
                extlinux/
     97135227   initramfs-5.3.7-301.fc31.armv7hl.img
                dtb-5.3.7-301.fc31.armv7hl/
     12531628   vmlinuz-5.3.7-301.fc31.armv7hl

    2 file(s), 2 dir(s)

    => addr_find mmc 1 vmlinuz-5.3.7-301.fc31.armv7hl
    => print loadaddr
    loadaddr=7c00000
    =>

Configuration
-------------

The command is only available if CONFIG_CMD_ADDR_FIND=y.

Return value
------------

The return value $? is set to 0 (true) if the command succeeds. If the device
cannot be found, the file does not exist or no suitable address could be found,
the return value $? is set to 1 (false).

See also
--------

* :doc:`size<size>` for the size of a file, which this command makes room for
* :doc:`load<load>` for reading the file once an address has been found
* :doc:`meminfo<meminfo>` for the memory layout and the region left free for
  images
