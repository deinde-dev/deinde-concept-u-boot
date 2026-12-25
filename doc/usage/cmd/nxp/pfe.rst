.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: pfe (command)

pfe command
===========

Synopsis
--------

::

    pfe help
    pfe pe pmem read <id> <addr> [<num>]
    pfe pe dmem read <id> <addr> [<num>]
    pfe pe dmem write <id> <val> <addr>
    pfe pe lmem read <offset> [<num>]
    pfe pe lmem write <val> <offset>
    pfe status pe [clear]
    pfe status bmu
    pfe status gpi
    pfe status hif
    pfe status tmu0_queues
    pfe status tmu1_queues
    pfe status tmu3_queues
    pfe expt <id>
    pfe stop

Description
-----------

The pfe command inspects the Packet Forwarding Engine of an NXP LS1012A SoC.
The PFE is a block of processing elements with memories and queues of their
own, so the command reads and writes those memories, reports the state of each
engine and of the blocks around them, and stops the engines.

id
    number of the processing element, in decimal

addr
    address within the engine's memory, in hex

offset
    offset into the shared LMEM, in hex

num
    number of 32-bit words to read, in decimal. The default is 1.

val
    value to write, in hex

The sub-commands are:

pe pmem read
    read an engine's program memory

pe dmem read, pe dmem write
    read and write an engine's data memory

pe lmem read, pe lmem write
    read and write the LMEM, which the engines share

status pe
    show the state, activity counter and packet counts of every class and TMU
    engine. With *clear*, reset those counts after reading them.

status bmu
    show the buffer counts of the two buffer management units

status gpi
    show the FIFO state of the two Ethernet GPIs and of the host GPI

status hif
    show the descriptor and DMA state of the host interface, and of the
    no-copy host interface

status tmuN_queues
    show the drop and transmit counts of each of the sixteen queues of TMU
    *N*. TMU 2 does not exist, so the sub-commands are tmu0_queues,
    tmu1_queues and tmu3_queues.

expt
    show the twenty registers an engine saves when it takes an exception

stop
    stop the host interface and every class and TMU engine, so that the PFE is
    quiet before the firmware is reloaded

A read of memory shows four words to a line, each line starting with the
address of its first word. The values are whatever the hardware holds.

Example
-------

The values in the examples below are those of an idle PFE; every one of them
is a register or a word of memory, so a board shows its own.

With no sub-command, or with *help*, the command lists what it takes::

    => pfe
    Usage: pfe [pe | status | expt ] <options>

This reads eight words of the data memory of engine 0, starting at 0x10::

    => pfe pe dmem read 0 10 8
    00000010: 00000000 0000000a 00000000 00000000
    00000020: 00000000 00000000 00000001 00000000

This shows the state of the host interface::

    => pfe status hif
    hif:
      tx curr bd:    3fe00040
      tx status:     0
      tx dma status: 0
      rx curr bd:    3fe00000
      rx status:     0
      rx dma status: 0
    hif nocopy:
      tx curr bd:    0
      tx status:     0
      tx dma status: 0
      rx curr bd:    0
      rx status:     0
      rx dma status: 0

A sub-command the command does not know is reported, with the usage line::

    => pfe bogus
    Unknown option: bogus
    Usage: pfe [pe | status | expt ] <options>

Configuration
-------------

The command is only available if CONFIG_FSL_PFE=y.

Return value
------------

The return value $? is set to 0 (true) except where the first argument is not
one of the sub-commands above, when it is set to 1 (false). A sub-command
which is given the wrong arguments shows its own usage line and still reports
success.

See also
--------

* :doc:`net<../net>` for the Ethernet devices the PFE provides
* :doc:`mdio<../mdio>` for the PHYs attached to those devices
