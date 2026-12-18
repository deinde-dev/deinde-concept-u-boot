.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: iodev (command)

iodev command
=============

Synopsis
--------

::

    iodev [ioep]

Description
-----------

The iodev command lists the FPGA io-endpoints of a Guntermann & Drunck board
and selects the one which the other two io-endpoint commands work on. An
io-endpoint is a packet interface in one of the board's FPGAs, used to carry
frames between the cards of a system.

The endpoints are named in the board's sysinfo node, as ioep0, ioep1 and so
on, each naming the endpoint's devicetree node. The command walks those names
in order and stops at the first one which is not there, so an endpoint whose
FPGA is disabled ends the listing rather than appearing in it.

With no argument the command lists the endpoints it finds, each by its number
and the name of its device, and then says which one is selected. There is no
selection to start with, so the other two commands refuse to run until this
command has made one.

ioep
    endpoint to select, counted from 0, decimal. The endpoint is probed, and
    stays selected until the command is given another one

Example
-------

This is a Gazerbeam, whose two endpoints are in the two FPGAs; the second FPGA
is disabled in the devicetree, so only the first endpoint is listed::

    => iodev
    IOEP 0:	fpga0_ep0

    No IOEP selected.
    => iodev 0
    => iodev
    IOEP 0:	fpga0_ep0

    Selected IOEP: fpga0_ep0

Selecting an endpoint which the devicetree does not have, or whose FPGA is
disabled, is refused::

    => iodev 1
    Invalid IOEP 1

Configuration
-------------

The command is available if CONFIG_CMD_IOLOOP=y, which also provides
:doc:`ioloop<ioloop>` and :doc:`ioreflect<ioreflect>`. The option can only be
set on a Gazerbeam board, which is the only board setting it.

Return value
------------

The return value $? is 0 (true) when the endpoints are listed or one is
selected. It is 1 (false) when the endpoint given does not exist, which the
command reports as *Invalid IOEP <n>*, and when the board has no sysinfo
device to find the endpoints through, which it does not report at all.

See also
--------

* :doc:`ioloop<ioloop>` for the loop test which runs on the selected endpoint
* :doc:`ioreflect<ioreflect>` for sending back what the selected endpoint
  receives
* :doc:`fpga<../fpga>` for loading the FPGA which holds the endpoints
* :doc:`misc<../misc>` for listing the misc-uclass devices, which is where the
  endpoints live
