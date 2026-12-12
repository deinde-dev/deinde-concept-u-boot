.. SPDX-License-Identifier: GPL-2.0+:

.. index::
   single: onenand (command)

onenand command
===============

Synopsis
--------

::

    onenand info
    onenand bad
    onenand read[.oob] <addr> <off> [<size>]
    onenand write[.yaffs] <addr> <off> [<size>]
    onenand erase [force] [<off> <size>]
    onenand test [<off> <size>]
    onenand dump[.oob] <off>
    onenand markbad <off> [<off> ...]

Description
-----------

The onenand command operates on a OneNAND device: a NAND array with its
controller, its ECC engine and a pair of buffers on the same die, reached
through a register interface rather than through a NAND controller of the
board's own. U-Boot finds the one chip at start-up, before the prompt
appears, and announces what it is::

    OneNAND 16MB 1.8V 16-bit (0x04)
    OneNAND version = 0x0121
    OneNAND: 16 MiB

There is no device selection: every sub-command works on that chip. It is
registered with the MTD layer as 'onenand0', so :doc:`mtd<mtd>` lists it
and can reach it as well, with partition names and page-sized transfers
which this command does not offer.

Sub-commands
~~~~~~~~~~~~

info
    print the name the chip is registered under

bad
    list the offset of every block marked bad

read
    copy <size> bytes from the chip into memory at <addr>

write
    copy <size> bytes from memory at <addr> onto the chip

erase
    erase the blocks holding the given range. The word 'force' before the
    range erases the bad blocks in it as well

test
    erase each block of the range, write a block of whatever the heap
    holds to it and read it back, reporting any block whose contents do
    not come back as written. **This destroys the data in the range.** The
    first two blocks are passed over, so that the boot loader cannot be
    overwritten

dump
    read a single page and print it as a hex dump, rather than storing it
    in memory

markbad
    mark the block holding each given offset as bad. There is no way back:
    the chip cannot be told that a block is good again

Suffixes
~~~~~~~~

.oob
    for read and dump, transfer or print the spare area rather than the
    data. For read the <size> is then a count of spare-area bytes, so it
    covers the spare areas of many more blocks than the same size of data
    would

.yaffs
    for write alone, take each page from memory with its spare area
    following it, which is the layout a YAFFS image has

Arguments
~~~~~~~~~

<addr> is a memory address, and <off> and <size> are offsets into the
chip, all in hex. A range which reaches past the end of the chip is
refused with 'total chip size (0x...) exceeded!', and a <size> equal to
the whole chip is announced as 'whole chip' rather than as an offset and
a size.

Both numbers may be left out of erase and test, which then cover the
whole chip. <size> may be left out of read and write, which then cover
what is left of the chip.

read and write work a whole erase block at a time, from the number of
blocks <size> holds, so a <size> smaller than one erase block transfers
nothing and reports '0 bytes'. A write must also start on a page
boundary. erase and test round the other way, erasing the whole of every
block the range touches, so a size of 2 still erases 128KB on a chip with
that erase size.

Bad blocks
~~~~~~~~~~

read and write skip any block marked bad without counting it against
<size>, so a transfer moves <size> bytes of good flash and ends further
into the chip than <size> alone would suggest. Where the bad blocks reach
the end of the chip there is nothing left to move and the command reports
the bytes it managed. erase and test keep to the range they are given,
passing over the bad blocks in it unless 'force' is used.

Example
-------

The sandbox build emulates a 16MB chip with a 2KB page and a 128KB erase
block, which makes a convenient illustration. A block must be erased
before it can be written, and what is written can be read back into
memory again::

    => onenand info
    onenand0
    => onenand erase 20000 20000

    OneNAND erase: offset 0x20000, size 0x20000
    OK
    => mw.b 1000 5a 20000
    => onenand write 1000 20000 20000

    OneNAND write: offset 0x20000, size 0x20000
     131072 bytes written: OK
    => onenand read 200000 20000 20000

    OneNAND read: offset 0x20000, size 0x20000
     131072 bytes read: OK
    => cmp.b 1000 200000 20000
    Total of 131072 byte(s) were the same

dump prints a page without needing an address, sixteen bytes of data to a
line and eight spare bytes to a line. '.oob' leaves the data out::

    => onenand dump 20000
    Page 00020000 dump:
    	5a 5a 5a 5a 5a 5a 5a 5a  5a 5a 5a 5a 5a 5a 5a 5a
    ...
    	5a 5a 5a 5a 5a 5a 5a 5a  5a 5a 5a 5a 5a 5a 5a 5a
    OOB:
    	ff ff ff ff ff ff ff ff
    ...
    	ff ff ff ff ff ff ff ff
    => onenand dump.oob 20000
    Page 00020000 dump:
    OOB:
    	ff ff ff ff ff ff ff ff
    ...
    	ff ff ff ff ff ff ff ff

The emulated chip has no bad block to start with, but one can be marked,
after which erase passes over it and read finds nothing to read in it::

    => onenand bad

    Device 0 bad blocks:
    => onenand markbad fe0000
    block 0x00fe0000 successfully marked as bad
    => onenand bad

    Device 0 bad blocks:
      00fe0000
    => onenand erase fe0000 20000

    OneNAND erase: offset 0xfe0000, size 0x20000
    Skip erase bad block 127 at 0xfe0000
    OK
    => onenand read 1000 fe0000 20000

    OneNAND read: offset 0xfe0000, size 0x20000
    Bad blocks 127 at 0xfe0000
     0 bytes read: OK

test writes over each block of the range in turn, and 'force' makes erase
take in the bad blocks as well::

    => onenand test 40000 20000

    OneNAND test: offset 0x40000, size 0x20000
    Testing block 2 at 0x40000...Done
    OK
    => onenand erase force

    OneNAND erase: whole chip
    OK

Return value
------------

The return value $? is 0 (true) if the operation succeeds and 1 (false)
if it fails, for instance because an offset or a size is not a number, or
because the range reaches past the end of the chip.

A missing or unrecognised sub-command, or one given too few or too many
arguments, produces a usage message and sets $? to 1. The command takes
no options, so an argument starting with '-' produces the same message.

Note that 'onenand bad' returns 0 whatever it finds, and that a read, a
write or an erase which skipped every block it was asked about still
returns 0, having done as much as it could.

See also
--------

* :doc:`mtd<mtd>` for the generic command, which reaches this chip as well
  as every other memory technology device
* :doc:`nand<nand>` for raw NAND, which needs a controller driver of the
  board's own and which this command does not reach
* :doc:`sf<sf>` for SPI flash, which this command does not reach either
* :doc:`ubi<ubi>` for named volumes on this chip, which hide the bad blocks
  this command exposes
