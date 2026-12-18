.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ioloop (command)

ioloop command
==============

Synopsis
--------

::

    ioloop <packetsize> [packets/sec]

Description
-----------

The ioloop command tests the packet path of an FPGA io-endpoint on a
Guntermann & Drunck board. It sends packets of its own making to the endpoint
selected with :doc:`iodev<iodev>` and counts what comes back, so the two
counters stay level as long as the path works and drift apart as soon as
packets are lost.

Something has to send the packets back for them to be counted, which is what
:doc:`ioreflect<ioreflect>` on the card at the other end is for. The command
itself only sends, receives and reports.

Each packet carries source address 1, packet type 1, the length asked for and
a payload of ascending bytes. The counters are reset when the command starts,
and the command runs until Ctrl-C is pressed.

The endpoint's error bits are read on every round and reported as they appear,
one line per bit: RX_PACKET_DROPPED, which also shows the whole status word,
RX_DIST_ERR, RX_LENGTH_ERR, RX_FRAME_CTR_ERR, RX_FCS_ERR and TX_ERR. Reading
them clears them, so each line is one new error rather than a standing
complaint.

packetsize
    size of the packet payload in bytes, decimal, at most 256, which is what
    the command's packet buffer holds

packets/sec
    rate to send at, decimal. Without it the command sends as fast as the
    endpoint will take the packets and prints no progress; with it the command
    waits 1/rate of a second between rounds and prints a line every *rate*
    packets

Example
-------

This runs the test on a Gazerbeam at ten 64-byte packets a second, against a
card running ioreflect. The columns are the number of packets still
outstanding, the number sent, the number received and the number of endpoint
errors seen::

    => iodev 0
    => ioloop 64 10
    d 0, tx 10, rx 10, err 0
    d 0, tx 20, rx 20, err 0
    d 0, tx 30, rx 30, err 0
    =>

Nothing is printed without a rate, so the test is silent until it is stopped
or the endpoint reports an error::

    => ioloop 64
    RX_FCS_ERR
    =>

A packet larger than the buffer, and a missing size, are both refused. Note
that an endpoint has to be selected first, since the command checks that
before it looks at its arguments::

    => ioloop 1000
    Packet size must be at most 256 bytes
    => ioloop
    ioloop - fpga io-endpoint looptest

    Usage:
    ioloop packetsize [packets/sec]

Configuration
-------------

The command is available if CONFIG_CMD_IOLOOP=y, which also provides
:doc:`iodev<iodev>` and :doc:`ioreflect<ioreflect>`. The option can only be set
on a Gazerbeam board, which is the only board setting it.

Return value
------------

The return value $? is 0 (true) when the test is stopped with Ctrl-C. It is 1
(false) when no endpoint has been selected, which the command reports as *No
device selected*, and when the packet size does not fit the buffer.

A missing packet size is reported as a usage error, which is also 1 (false).

See also
--------

* :doc:`iodev<iodev>` for selecting the endpoint the test runs on
* :doc:`ioreflect<ioreflect>` for the other end of the test, which sends the
  packets back
* :doc:`hydrate<hydrate>` for the equivalent link test on a ControlCenter DC
  board, whose FPGA is reached over PCIe
* :doc:`fpga<../fpga>` for loading the FPGA which holds the endpoint
