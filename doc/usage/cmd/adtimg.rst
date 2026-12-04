.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: adtimg (command)

adtimg command
==============

Synopsis
--------

::

    adtimg addr <addr>
    adtimg dump
    adtimg get dt --index=<index> [<avar> [<svar>]]

Description
-----------

The adtimg command inspects an Android DTB/DTBO image held in memory. Such an
image is a table of device tree blobs, each with an identifier which the boot
process uses to pick the blob matching the board. The command reports what the
table holds and where each blob is, so that a blob can be passed on to
:doc:`fdt<fdt>` or :doc:`bootm<bootm>`.

The image is not read from a device: it must already be in memory, loaded by
whatever means the board provides.

The command keeps a working image address, in the same way as the
:doc:`fdt<fdt>` command keeps a working FDT. It is set by the *addr*
sub-command and the other sub-commands act on it.

adtimg addr
~~~~~~~~~~~

::

    adtimg addr <addr>

Set the working image address to <addr>, given in hex. The header is not
checked, so the address may be set before the image is copied there.

adtimg dump
~~~~~~~~~~~

::

    adtimg dump

Print the image header, then each table entry and the size and root
*compatible* string of the blob it points at.

adtimg get dt
~~~~~~~~~~~~~

::

    adtimg get dt --index=<index> [<avar> [<svar>]]

Report the address and size of the blob at <index>, counting from 0. The index
is read in decimal, or in hex with a '0x' prefix.

With neither variable given, the address and size are printed. With <avar>
only, the address is stored in that environment variable and the size is
printed. With both, the address goes in <avar>, the size goes in <svar> and
nothing is printed.

addr
    address of the image in RAM (hex)

index
    index of the wanted blob in the image, counting from 0

avar
    name of an environment variable to hold the blob address (hex)

svar
    name of an environment variable to hold the blob size (hex)

Example
-------

This shows an image holding two device trees, loaded at 0x1000000 on
sandbox::

    => load hostfs - 1000000 dtb.img
    31068 bytes read in 0 ms
    => adtimg addr 1000000
    => adtimg dump
    dt_table_header:
                   magic = d7b7ab1e
              total_size = 31068
             header_size = 32
           dt_entry_size = 32
          dt_entry_count = 2
       dt_entries_offset = 32
               page_size = 2048
                 version = 0
    dt_table_entry[0]:
                 dt_size = 7581
               dt_offset = 128
                      id = 00000001
                     rev = 00000000
               custom[0] = 00000000
               custom[1] = 00000000
               custom[2] = 00000000
               custom[3] = 00000000
               (FDT)size = 7581
         (FDT)compatible = sandbox-other
    dt_table_entry[1]:
                 dt_size = 22876
               dt_offset = 8192
                      id = 00000002
                     rev = 00000000
               custom[0] = 00000000
               custom[1] = 00000000
               custom[2] = 00000000
               custom[3] = 00000000
               (FDT)size = 22876
         (FDT)compatible = sandbox

The address and size of an entry can be printed::

    => adtimg get dt --index=0
    0x1000080, 0x1d9d (7581)

or put in environment variables, ready for another command::

    => adtimg get dt --index=1 fdt_addr fdt_size
    => printenv fdt_addr fdt_size
    fdt_addr=1002000
    fdt_size=595c
    => fdt addr $fdt_addr
    Working FDT set to 1002000

With only the address variable named, the size is printed instead of being
stored::

    => adtimg get dt --index=1 fdt_addr
    0x595c (22876)

Configuration
-------------

The command is only available if CONFIG_CMD_ADTIMG=y.

Return value
------------

The return value $? is 0 (true) if the sub-command succeeds. It is set to 1
(false) if the image address is unset or the image has no table header, if the
index is not a number or is past the end of the table, if an option is not
recognised, if an extra argument follows the variable names, or if an
environment variable cannot be set.

Where no sub-command is named, or the wrong number of arguments is given to
*addr* or *dump*, the usage message is shown and $? is set to 1 as well.

See also
--------

* :doc:`abootimg<abootimg>` for the Android boot image, which carries its own
  DTB area rather than a table of blobs
* :doc:`fdt<fdt>` for working with a blob once its address is known
* :doc:`bootm<bootm>` for booting a kernel with the chosen blob
