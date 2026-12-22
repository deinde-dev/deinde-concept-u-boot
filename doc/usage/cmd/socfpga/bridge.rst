.. SPDX-License-Identifier: GPL-2.0-or-later

.. index::
   single: bridge (command)

bridge command
==============

Synopsis
--------

::

    bridge enable [mask]
    bridge disable [mask]

Description
-----------

The bridge command takes the AXI bridges which join the hard processor system
(HPS) of an Altera SoCFPGA to the FPGA fabric out of reset, or puts them back
into it. There are three of them: HPS-to-FPGA, through which the processor
reaches logic in the fabric; lightweight HPS-to-FPGA, a narrow port for the
control registers of that logic; and FPGA-to-HPS, through which the fabric
masters the HPS peripherals and SDRAM.

The bridges are held in reset while the FPGA holds no design to talk to, and
programming the fabric puts them back: socfpga_load() shuts all three down
before it writes a bitstream to the FPGA manager, so a *fpga load* leaves the
design unreachable until this command opens the bridges again.

mask
    Bridges to act on, in hex: bit 0 HPS-to-FPGA, bit 1 lightweight
    HPS-to-FPGA and bit 2 FPGA-to-HPS. A bit which is set names a bridge to
    act on and a bit which is clear leaves that bridge alone. With no mask
    every bridge is acted on.

Only the first letter of the sub-command is looked at, so *bridge e* and
*bridge d* work as well as the full words.

Each SoCFPGA family implements the command with a do_bridge_reset() of its
own, and they do not all honour the mask:

Cyclone V and Arria V
    *bridge enable* writes the mask into the first two handoff registers of
    the system manager, restores the FPGA interface and SDRAM port settings
    which the preloader left in the others, and releases the named bridges.
    *bridge disable* ignores the mask and puts all three bridges back into
    reset, leaving only the on-chip RAM mapped in the L3 interconnect. Note
    *bridge enable 0* names no bridge, so on this family it disables all
    three rather than doing nothing.

Arria 10
    The mask is ignored in both directions: *bridge enable* releases every
    bridge the preloader handed over and *bridge disable* resets all of them.

Stratix 10, Agilex, Agilex 5, Agilex 7M and N5X
    The mask is honoured both ways. The command first reads the fpgaconfig
    register of the system manager and does nothing unless the FPGA is
    configured. On Stratix 10 the mask carries three more bits than the help
    text lists, for the FPGA-to-SDRAM ports: bit 3 f2sdram0, bit 4 f2sdram1
    and bit 5 f2sdram2. Where U-Boot runs above ATF the work is done by an
    SMC call rather than by writing the reset manager directly.

On a board using the SDM mailbox, *fpga loadb* and *fpga loadbp* enable every
bridge themselves once the FPGA is configured, printing 'Enable FPGA
bridges', so this command is for the cases that path does not cover.

Example
-------

The output below is derived from the code rather than captured, since none of
these boards can be run in a test environment.

Program the FPGA of a Cyclone V board and open the bridges to the design just
loaded. Neither command prints anything of its own::

    => load mmc 0:1 0x2000000 soc_system.rbf
    2943392 bytes read in 139 ms (20.2 MiB/s)
    => fpga load 0 0x2000000 0x2ce9a0
    => bridge enable

Open the lightweight bridge alone, leaving the other two in reset::

    => bridge enable 2

Shut the bridges again, before handing the board to an operating system which
configures the FPGA for itself::

    => bridge disable

On an Agilex or Stratix 10 board the bridges cannot be touched until the
Secure Device Manager has configured the FPGA::

    => bridge enable
    FPGA not ready. Bridge reset aborted!

An argument which is neither 'enable' nor 'disable' shows the usage message::

    => bridge reset
    bridge - SoCFPGA HPS FPGA bridge control

    Usage:
    bridge enable [mask] - Enable HPS-to-FPGA (Bit 0), LWHPS-to-FPGA (Bit 1), FPGA-to-HPS (Bit 2) bridges
    bridge disable [mask] - Disable HPS-to-FPGA (Bit 0), LWHPS-to-FPGA (Bit 1), FPGA-to-HPS (Bit 2) bridges

Configuration
-------------

The command has no config option of its own. It is in
arch/arm/mach-socfpga/misc.c, which the Makefile adds for every SoCFPGA
build, so each of those boards carries it; the command itself is left out of
an xPL build.

Return value
------------

The return value $? is set to 0 (true) whenever one of the two sub-commands
runs, including where the bridges are not in fact touched: do_bridge_reset()
returns nothing, so a mask naming no bridge the SoC knows, or an FPGA which
is not configured, still counts as success.

It is set to 1 (false), and the usage message is shown, if no sub-command is
given, if the sub-command starts with a letter other than 'e' or 'd', or if
more than two arguments are given.

See also
--------

* :doc:`fpga<../fpga>` for programming the fabric the bridges reach, which
  shuts them down first
* :doc:`dmareset<../dmareset>` for releasing the DMA channels which fabric
  logic drives on a Cyclone V
* :doc:`md<../md>` for reading the registers of that logic once the lightweight
  bridge is open
