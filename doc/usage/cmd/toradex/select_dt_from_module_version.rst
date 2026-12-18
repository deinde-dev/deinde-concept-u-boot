.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: select_dt_from_module_version (command)

select_dt_from_module_version command
=====================================

Synopsis
--------

::

    select_dt_from_module_version

Description
-----------

The select_dt_from_module_version command works out which Apalis iMX8 module
the board is, and records the answer in two environment variables which the
boot script reads when it builds the name of the devicetree to load:

variant
    an empty string on a V1.0 module and *-v1.1* on a V1.1 one

soc
    *imx8qp* on a module with an i.MX 8QuadPlus and *imx8qm* on one with an
    i.MX 8QuadMax

The SoC comes from the part itself. The PCB revision is read from two pins,
GPIO1_18 and GPIO1_19, which the module ties to say which revision it is: the
command muxes them onto the MIPI DSI0 pads, reads them as inputs and then
puts the pads back the way they were, so as not to leave the pull-ups
drawing current. Both high means V1.0 and only the upper one high means
V1.1; any other combination is reported and treated as V1.1.

board_late_init() runs the same code at every start, so the variables are
already set by the time the prompt appears. The command is there to set them
again, after an *env default* or after they have been changed by hand.

The command takes no argument, and ignores any it is given.

Example
-------

The output is derived from the code rather than captured, since this module
cannot be run in a test lab.

On a V1.1 module with an i.MX 8QuadMax the command says nothing and leaves
the two variables behind::

    => select_dt_from_module_version
    => echo $soc$variant
    imx8qm-v1.1
    =>

A module whose revision pins read as neither of the two combinations is
reported, and treated as the later revision::

    => select_dt_from_module_version
    Unknown PCB version=0x0, default to V1.1
    =>

Configuration
-------------

The command is built for the Apalis iMX8 module, whose board code builds it
unconditionally in the main U-Boot build. There is no option for it. The
Colibri iMX8X does the same work in its own board code, but has no command
for it.

Return value
------------

The return value $? is always 0 (true). A revision the command does not
recognise is reported but is not an error, and nothing else it does can
fail.

See also
--------

* :doc:`cfgblock<cfgblock>` for the module's product ID and serial number,
  which are held in storage rather than on pins
* :doc:`fdt<../fdt>` for the devicetree these variables help name, once it is
  loaded
* :doc:`env<../env>` for showing and changing the two variables
