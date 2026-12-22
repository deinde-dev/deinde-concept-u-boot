.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ecc (command)

ecc command
===========

Synopsis
--------

::

    ecc status
    ecc captureclear
    ecc sbecnt <count>
    ecc sbethr <threshold>
    ecc errdisable <[+|-]sbe|mbe|mse|all>
    ecc errdetectclr <mme|sbe|mbe|mse|all>
    ecc injectdatahi <mask>
    ecc injectdatalo <mask>
    ecc injectecc <mask>
    ecc inject <en|dis>
    ecc mirror <en|dis>
    ecc testdw <addr> <count>
    ecc testword <addr> <count>

Description
-----------

The ecc command reaches the error-checking and correction features of the
DDR controller of an MPC83xx SoC: it shows what the controller has detected,
clears what it has recorded, and injects errors so that the handling of a
single- or multiple-bit error can be tried out on a board which is working.

It writes the controller's registers directly, at CONFIG_SYS_IMMR, so every
sub-command takes effect at once.

status
    show every ECC register the controller has, decoded, as described below

captureclear
    clear the five capture registers, which hold the address, the data and
    the attributes of the last error

sbecnt
    set the single-bit error counter, 0 to 255. The controller counts
    corrected single-bit errors here and reports one once the count passes
    the threshold

sbethr
    set the single-bit error threshold, 0 to 255

errdisable
    set or clear a bit of the error disable register, so that the controller
    stops or resumes reporting that kind of error. The argument names the
    kind — *sbe* for a single-bit error, *mbe* for a multiple-bit one, *mse*
    for a memory select error, or *all* for the three together — with '+' to
    disable reporting and '-' to enable it

errdetectclr
    clear a bit of the error detect register, which is where the controller
    records what it has seen: *mme* for multiple memory errors, *sbe*, *mbe*,
    *mse* or *all*

injectdatahi and injectdatalo
    set the high and low halves of the 64-bit mask of data bits to corrupt on
    the next write, in hex

injectecc
    set the mask of ECC check bits to corrupt, 0x00 to 0xff

inject
    turn error injection on or off

mirror
    turn the ECC mirror byte on or off, which sends the check bits over the
    data pins instead

testdw and testword
    inject an error into each of *count* double words from *addr* and read it
    back, so that the controller reports it. Both turn injection on, write a
    known pattern, turn injection off, provoke the error and then write the
    region again so that the memory is left with good check bits. testdw uses
    double word accesses throughout; testword writes two single words
    instead, so the bus turns the second into a read-modify-write and the
    error comes from that. Interrupts are disabled while either runs, and
    *addr* must be a multiple of 8

What `ecc status` shows
~~~~~~~~~~~~~~~~~~~~~~~

The listing follows the controller's registers in order: whether ECC is
enabled in SDRAM_CFG, then the three interrupt enables, the three error
disables, the injection masks, the single-bit error threshold and counter,
what the controller has detected, and finally the capture registers, which
give the address, the data and the attributes — beat number, transaction
size, source and type — of the last error.

Example
-------

The output below is derived from the code rather than captured, since no
MPC83xx board can be run in a test environment. It is what a board shows
once its DDR initialisation has enabled ECC, written the whole of memory to
give it good check bits and then enabled error reporting: the threshold is
the maximum the initialisation sets, the counter is back at zero and nothing
has been detected or captured::

    => ecc status

    ECC mode: ON

    Memory Error Interrupt Enable:
      Multiple-Bit Error Interrupt Enable: 0
      Single-Bit Error Interrupt Enable: 0
      Memory Select Error Interrupt Enable: 0

    Memory Error Disable:
      Multiple-Bit Error Disable: 0
      Single-Bit Error Disable: 0
      Memory Select Error Disable: 0

    Memory Data Path Error Injection Mask High/Low: 00000000 00000000
    Memory Data Path Error Injection Mask ECC:
      ECC Mirror Byte: 0
      ECC Injection Enable: 0
      ECC Error Injection Mask: 0x00

    Memory Single-Bit Error Management (0..255):
      Single-Bit Error Threshold: 255
      Single-Bit Error Counter: 0

    Memory Error Detect:
      Multiple Memory Errors: 0
      Multiple-Bit Error: 0
      Single-Bit Error: 0
      Memory Select Error: 0

    Memory Error Address Capture: 0x00000000
    Memory Data Path Read Capture High/Low: 00000000 00000000
    Memory Data Path Read Capture ECC: 0x00

    Memory Error Attributes Capture:
     Data Beat Number: 0
      Transaction Size: 0
      Transaction Source: 0
      Transaction Type: 0
      Error Information Valid: 0

Corrupt one check bit on the next write, then provoke a single-bit error in
two double words at 0x100000 and look at what the controller recorded::

    => ecc injectecc 01
    => ecc testdw 100000 2
    => ecc status

A count outside 0 to 255 is refused::

    => ecc sbethr 300
    Incorrect Counter value, should be 0..255

So is a flag the sub-command does not know::

    => ecc errdisable +foo
    Incorrect err_disable field

An address which is not a multiple of 8 is refused as well::

    => ecc testdw 100004 1
    Address not aligned on double word boundary

Configuration
-------------

The command is only available if CONFIG_DDR_ECC_CMD=y, which is default y
and needs CONFIG_DDR_ECC=y and CONFIG_MPC83xx=y. No board in the tree
enables CONFIG_DDR_ECC, since it is only right where the board has ECC DRAM
fitted, so the command has to be turned on for the board it is wanted on.

Return value
------------

The return value $? is 0 (true) if the sub-command succeeds. It is 1 (false)
if a count or an injection mask is out of range, if a flag or an *en*/*dis*
word is not recognised, or if the address given to testdw or testword is not
a multiple of 8. An unknown sub-command, or one given the wrong number of
arguments, shows the usage message and $? is 1 (false).

See also
--------

* :doc:`reginfo<../reginfo>` for the memory map and bus registers of a PowerPC
  SoC
* :doc:`bdinfo<../bdinfo>` for the size of memory the controller was set up for
* :doc:`md<../md>` for reading one of these registers by address
* :doc:`mtest<../mtest>` for testing memory without touching the ECC logic
