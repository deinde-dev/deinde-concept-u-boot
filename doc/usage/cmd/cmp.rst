.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: cmp (command)

cmp command
===========

Synopsis
--------

::

    cmp [.b, .w, .l, .q] addr1 addr2 count
    cmp <path1> <path2>

Description
-----------

The cmp command compares two memory areas, or two files in the VFS. The
memory form takes hexadecimal numbers. An argument which is not a
hexadecimal number, such as a path, selects the file form. A file whose
name is also a hexadecimal number, such as ``cafe``, needs a directory as
well, as in ``./cafe``.

Comparing memory
~~~~~~~~~~~~~~~~

By default the cmp command works on four byte (32-bit) values. By appending .b, .w, .l, .q the size of the
values is controlled:

cmp.b
    compare 1 byte (8-bit) values

cmp.w
    compare 2 byte (16-bit) values

cmp.l
    compare 4 byte (32-bit) values

cmp.q
    compare 8 byte (64-bit) values

The parameters are used as follows:

addr1
    Address of the first memory area.

addr2
    Address of the second memory area.

count
    Number of values to compare (as hexadecimal number), which is not the
    same as the number of bytes unless cmp.b is used.

Comparing files
~~~~~~~~~~~~~~~

Nothing is printed if the two files are the same. Otherwise the command
shows the offset of the first byte which differs, or reports that the
files differ in size if one is the same as the start of the other.

path1, path2
    Paths of the two files to compare

Example
-------

In the example below the strings "Hello world\n" and "Hello World\n" are written
to memory and then compared.

::

    => mm.b 0x1000000
    01000000: 00 ? 48
    01000001: 00 ? 65
    01000002: 00 ? 6c
    01000003: 00 ? 6c
    01000004: 00 ? 6f
    01000005: 00 ? 20
    01000006: 00 ? 77
    01000007: 00 ? 6f
    01000008: 00 ? 72
    01000009: 00 ? 6c
    0100000a: 00 ? 64
    0100000b: 00 ? 0d
    0100000c: 00 ? => <INTERRUPT>
    => mm.b 0x101000
    00101000: 00 ? 48
    00101001: 00 ? 65
    00101002: 00 ? 6c
    00101003: 00 ? 6c
    00101004: 00 ? 6f
    00101005: 00 ? 20
    00101006: 00 ? 57
    00101007: 00 ? 6f
    00101008: 00 ? 72
    00101009: 00 ? 6c
    0010100a: 00 ? 64
    0010100b: 00 ? 0d
    0010100c: 00 ? => <INTERRUPT>
    => cmp 0x1000000 0x101000 0xc
    word at 0x01000004 (0x6f77206f) != word at 0x00101004 (0x6f57206f)
    Total of 1 word(s) were the same
    => cmp.b 0x1000000 0x101000 0xc
    byte at 0x01000006 (0x77) != byte at 0x00101006 (0x57)
    Total of 6 byte(s) were the same
    => cmp.w 0x1000000 0x101000 0xc
    halfword at 0x01000006 (0x6f77) != halfword at 0x00101006 (0x6f57)
    Total of 3 halfword(s) were the same
    => cmp.l 0x1000000 0x101000 0xc
    word at 0x01000004 (0x6f77206f) != word at 0x00101004 (0x6f57206f)
    Total of 1 word(s) were the same
    => cmp.q 0x1000000 0x101000 0xc
    double word at 0x01000000 (0x6f77206f6c6c6548) != double word at 0x00101000 (0x6f57206f6c6c6548)
    Total of 0 double word(s) were the same

Compare two files::

    => cmp /host/Kbuild /tmp/Kbuild
    => cmp /host/Kbuild /host/Makefile
    '/host/Kbuild' and '/host/Makefile' differ at offset 0x22

Configuration
-------------

The cmp command is only available if CONFIG_CMD_MEMORY=y. The cmp.q command is
only available on 64-bit targets. Comparing files needs CONFIG_CMD_VFS_EXTRA=y
as well.

Return value
------------

The return value $? is true (0) if the compared memory areas, or files, are
equal. The return value is false (1) if they differ, if the data size is not
one of those listed above, or if a file cannot be read.

The command reports how many values it found the same before stopping, which
is the position of the first difference where there is one.

See also
--------

* :doc:`cp<cp>` for copying one of the regions over the other
* :doc:`md<md>` for showing where two regions differ
* :doc:`ms<ms>` for searching one region for a value, rather than comparing
  two
* :doc:`aes<aes>` for producing a region to compare, by decrypting another one
* :doc:`base<base>` for the offset cmp adds to both addresses
* :doc:`ddr<ti/ddr>` for comparing two regions of the DRAM of a TI SoC, which
  checks that both lie within it first
