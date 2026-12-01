.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: loadm (command)

loadm command
=============

Synopsis
--------

::

    loadm <src_addr> <dst_addr> <size>

Description
-----------

The loadm command copies memory content from a source address to a
destination address. Where CONFIG_CMD_BOOTEFI is enabled it also sets up a
"Mem" EFI boot device, so that the copy can be started with
:doc:`bootefi<bootefi>`.

All three arguments are required and all three are read as hexadecimal,
whether or not they carry a 0x prefix.

src_addr
    start address of the memory location to be loaded

dst_addr
    destination address of the byte stream to be loaded

size
    number of bytes to be copied. It cannot be 0 (zero).

Example
-------

Fill four words with a pattern, copy them elsewhere and look at both
regions::

    => mw 1000 aabbccdd 4
    => md 1000 4
    00001000: aabbccdd aabbccdd aabbccdd aabbccdd  ................
    => loadm 1000 2000 10
    loaded bin to memory: size: 16
    => md 2000 4
    00002000: aabbccdd aabbccdd aabbccdd aabbccdd  ................

Note that the size is given in hexadecimal and reported in decimal.

Configuration
-------------

The command is only available if CONFIG_CMD_LOADM=y.

Return value
------------

The return value $? is 0 (true) if the bytes are copied. It is 1 (false) if
the size is zero, and the usage message is shown if the command is given
anything other than three arguments.

See also
--------

* :doc:`cp<cp>` for copying memory without setting up an EFI boot device
* :doc:`md<md>` for looking at either region
* :doc:`cmp<cmp>` for checking that the copy matches the source
* :doc:`loadb<loadb>` for loading an image over a serial line rather than
  from memory
* :doc:`bootefi<bootefi>` for starting the image the command has copied
