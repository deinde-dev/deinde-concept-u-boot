.. SPDX-License-Identifier: GPL-2.0-or-later

.. index::
   single: dmareset (command)

dmareset command
================

Synopsis
--------

::

    dmareset <channel 0-7> [<channel 0-7> ...]

Description
-----------

The dmareset command releases one or more DMA channels of a Cyclone V SoC from
reset, so that logic in the FPGA can drive them over the PL330 handshake
interface of the ARM PrimeCell DMA controller.

Each of the eight channels has a bit in the per2modrst register of the reset
manager, at 0xffd05018, where a 1 holds the channel in reset. The command
clears the bit of every channel it is given and writes the register back, so
the channels not named keep their state, whether in reset or out of it. The
command only releases a channel; it cannot put one back into reset.

channel
    DMA channel number, from 0 to 7

Every channel is checked before any of them is released, so a command naming
a channel outside that range changes nothing.

Example
-------

Release two channels::

    => dmareset 0 1
    PL330 DMA channel 0 reset released
    PL330 DMA channel 1 reset released

A channel which does not exist is refused, and the register is left alone::

    => dmareset 8
    Error: channel must be 0-7
    dmareset - Release PL330 DMA channel reset(s) for SoCFPGA

    Usage:
    dmareset <channel 0-7> [<channel 0-7> ...]
        - release the reset of one or more DMA channels

Configuration
-------------

The command is only available if CONFIG_CMD_C5_PL330_DMA=y. The symbol depends
on CONFIG_ARCH_SOCFPGA_CYCLONE5, since both the register and its layout belong
to that SoC.

Return value
------------

The return value $? is set to 0 (true) if the channels are released. It is set
to 1 (false) if no channel is given, or a channel is outside the range 0 to 7,
and the usage message is shown.

See also
--------

* :doc:`fpga<fpga>` for loading the FPGA design which drives the released
  channels
* :doc:`md<md>` for reading the reset manager registers, which show the state
  of the other resets as well
* :doc:`mw<mw>` for changing a reset bit the command does not cover
* :doc:`bridge<socfpga/bridge>` for the other reset the fabric needs released,
  on the bridges which join it to the processor
