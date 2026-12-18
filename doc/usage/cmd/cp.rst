.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: cp (command)

cp command
==========

Synopsis
--------

::

    cp source target count
    cp.b source target count
    cp.w source target count
    cp.l source target count
    cp.q source target count
    cp [-r] <src>... <dest>

Description
-----------

The cp command copies memory, or copies files in the VFS. The memory form
takes hexadecimal numbers. An argument which is not a hexadecimal number,
such as a path, or an option such as ``-r``, selects the file form. A file
whose name is also a hexadecimal number, such as ``cafe``, needs a
directory as well, as in ``./cafe``.

Copying memory
~~~~~~~~~~~~~~

The cp command is used to copy *count* chunks of memory from the *source*
address to the *target* address. If the *target* address points to NOR flash,
the flash is programmed. When the *target* address points at ordinary memory,
memmove() is used, so the two regions may overlap.

The number of bytes in one chunk is defined by the suffix, defaulting to 4
bytes:

====== ==========
suffix chunk size
====== ==========
.b     1 byte
.w     2 bytes
.l     4 bytes
.q     8 bytes
<none> 4 bytes
====== ==========

source
        source address, hexadecimal

target
        target address, hexadecimal

count
        number of chunks to be copied, hexadecimal

Copying files
~~~~~~~~~~~~~

The file form works in the same way as :doc:`fs cp<fs>`. It copies the
file at *src* to *dest*, or into *dest* if that is a directory. With more
than one *src*, *dest* must be a directory.

-r
        copy a directory, along with everything in it

src
        path of a file to copy, or of a directory with ``-r``

dest
        path of the copy, or of a directory to copy into

Examples
--------

The example device has a NOR flash where the lower part of the flash is
protected. We first copy to RAM, then to unprotected flash. Last we try to
write to protected flash.

::

    => mtd list
    List of MTD devices:
    * nor0
      - device: flash@0
      - parent: root_driver
      - driver: cfi_flash
      - path: /flash@0
      - type: NOR flash
      - block size: 0x20000 bytes
      - min I/O: 0x1 bytes
      - 0x000000000000-0x000002000000 : "nor0"
    => cp.b 4020000 5000000 200000
    => cp.b 4020000 1e00000 20000
    Copy to Flash... done
    => cp.b 4020000 0 20000
    Copy to Flash... Can't write to protected Flash sectors
    =>

Copy a file, then a directory with what is in it::

    => cp /host/Kbuild /tmp
    913 bytes copied
    => cp -r /host/doc/usage /tmp
    1447838 bytes copied

Configuration
-------------

The cp command is available if CONFIG_CMD_MEMORY=y. Support for 64 bit words
(cp.q) is only available on 64-bit targets. Copying to flash depends on
CONFIG_MTD_NOR_FLASH=y. Copying files needs CONFIG_CMD_VFS_EXTRA=y as well.

Return value
------------

The return value $? is 0 (true) if the copy succeeds. It is 1 (false) if the
count is zero, if the data size is not one of those listed above, if
programming the flash fails, or if a file cannot be copied.

See also
--------

* :doc:`cmp<cmp>` for checking that the copy matches the source
* :doc:`md<md>` for looking at either region
* :doc:`mw<mw>` for filling a region with a constant value instead of a copy
* :doc:`base<base>` for the offset cp adds to both addresses
* :doc:`loadm<loadm>` for copying an image and setting up an EFI boot device
  for it
* :doc:`fdt<fdt>` for working on a device tree, which is often copied to
  writable memory first
* :doc:`flinfo<flinfo>` for the flash banks and sectors a copy can reach
* :doc:`erase<erase>` for erasing a flash sector, which a copy to it needs
  first
* :doc:`protect<protect>` for the protection which stops a copy to flash
* :doc:`emsdp<synopsys/emsdp>` for the write-protection which stops a copy to
  the non-volatile memory of the ARC EM SDP board
