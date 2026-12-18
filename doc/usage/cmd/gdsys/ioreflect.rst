.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ioreflect (command)

ioreflect command
=================

Synopsis
--------

::

    ioreflect [reportrate]

Description
-----------

The ioreflect command sends back whatever the selected FPGA io-endpoint of a
Guntermann & Drunck board receives. It is the far end of the test which
:doc:`ioloop<ioloop>` runs: one card reflects while the other sends and counts,
so a packet which comes back has crossed the path in both directions.

The endpoint is the one selected with :doc:`iodev<iodev>`. Each received
packet is sent back with its header as it arrived, so the reflection says
nothing about the contents being right, only that the packet made the trip.
The counters are reset when the command starts, and the command runs until
Ctrl-C is pressed.

The endpoint's error bits are read on every round and counted, but not
reported one by one as ioloop reports them: a reflector is usually left
running unwatched, and the error count in the progress line is what it has to
say.

reportrate
    number of packets between progress lines, decimal. Without it the command
    prints nothing at all

Example
-------

This leaves a Gazerbeam reflecting, with a line every 100 packets. The two
columns are the number of packets sent back and the number of endpoint errors
seen::

    => iodev 0
    => ioreflect 100
    refl 100, err 0
    refl 200, err 0
    refl 300, err 0
    =>

An endpoint has to be selected first::

    => ioreflect
    No device selected

Configuration
-------------

The command is available if CONFIG_CMD_IOLOOP=y, which also provides
:doc:`iodev<iodev>` and :doc:`ioloop<ioloop>`. The option can only be set on a
Gazerbeam board, which is the only board setting it.

Return value
------------

The return value $? is 0 (true) when the command is stopped with Ctrl-C. It is
1 (false) when no endpoint has been selected, which the command reports as *No
device selected*.

See also
--------

* :doc:`iodev<iodev>` for selecting the endpoint to reflect on
* :doc:`ioloop<ioloop>` for the other end of the test, which sends the packets
* :doc:`hydrate<hydrate>` for the equivalent link test on a ControlCenter DC
  board, whose FPGA is reached over PCIe
* :doc:`fpga<../fpga>` for loading the FPGA which holds the endpoint
