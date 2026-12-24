.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: ddrm (command)
   single: ddr (UniPhier command)

ddrm command
============

Synopsis
--------

::

    ddrm
    ddrm zq
    ddrm wbdl
    ddrm rbdl
    ddrm wld
    ddrm dqsgd
    ddrm mdl
    ddrm reg

Description
-----------

The ddrm command shows the delays the DDR Multi PHY of a UniPhier SoC arrived
at when it trained itself against the DRAM. Training happens in SPL, long
before the command can be run, so this is the only way to see what it settled
on; it is a bring-up aid for a new board or a new DRAM part, where a lane with
a delay far from its neighbours points at the wiring.

Each sub-command dumps one group of delays. With no sub-command at all the
command dumps every group, in the order below.

zq
    the impedance calibration results, one line per ZQ block: pull-down and
    pull-up for the data pins (ZPD, ZPU) and for the output drivers (OPD,
    OPU), then the two divider values (ZDV, ODV).

wbdl, rbdl
    the write and read bit delay lines, one line per byte lane: a delay for
    each of the eight data bits, then for the data mask. The write dump has a
    column for the strobe as well and ends with the lane's write data delay
    in brackets; the read dump ends with the delay of each edge of the
    strobe, also in brackets.

wld
    the write levelling delay, one column per rank: the delay, then the
    system latency as an offset in whole clock cycles.

dqsgd
    the DQS gating delay, in the same shape as *wld*.

mdl
    the master delay line of each byte lane: the initial and target periods
    the PHY measured, and the delay it set.

reg
    the raw PHY registers, one line each, with the register number, its name,
    its address and its value. The byte-lane registers follow the global ones.

The delays are shown in decimal. A UniPhier SoC has more than one PHY (a Pxs2
or LD6b has three, of four, four and two byte lanes), so each line names the
PHY as well as the lane or block within it.

The command reads the SoC ID from the revision register to find the PHY
addresses, so it fails on a UniPhier SoC which U-Boot does not know about.
A sub-command it does not recognise is ignored: the command prints nothing
and succeeds.

CONFIG_CMD_DDRMPHY_DUMP enables the command. It is ``default y`` on the Pxs2
and LD6b, which are the SoCs with this PHY.

The ddr command
~~~~~~~~~~~~~~~

The SoCs with the plain DDR PHY rather than the Multi PHY, which are the LD4,
Pro4, sLD8 and LD11, carry a command of the same shape called **ddr**. It is
built from cmd_ddrphy.c beside this command's cmd_ddrmphy.c and enabled by
CONFIG_CMD_DDRPHY_DUMP, and it takes the same sub-commands except *zq*, which
that PHY has no registers for. The dumps are the same but for the read bit
delay line, which reports one strobe delay there rather than one per edge,
and for how many PHYs and lanes each SoC has: an LD11 has one PHY of four
byte lanes, and an LD4, Pro4 or sLD8 two PHYs of two.

Note this is not the ddr command documented at :doc:`ddr<../ti/ddr>`, which is
a different command of the same name on Texas Instruments SoCs. A board has
one or the other, never both.

Example
-------

This is on a UniPhier LD6b board. The output is derived from the code rather
than captured, since no UniPhier board can be run here, and the delays
themselves are what training arrived at on one board with one DRAM part:
another board shows different figures::

    => ddrm mdl

    --- Master Delay Line ---
              IPRD TPRD MDLD
    PHY0DX0:   21   21   42
    PHY0DX1:   21   21   42
    PHY0DX2:   21   22   43
    PHY0DX3:   21   21   42
    PHY1DX0:   21   21   42
    PHY1DX1:   22   21   43
    PHY1DX2:   21   21   42
    PHY1DX3:   21   21   42
    PHY2DX0:   21   21   42
    PHY2DX1:   21   21   43

Return value
------------

The return value $? is 0 if the SoC is one the command has PHY addresses for,
and 1 otherwise, in which case it reports an unsupported SoC and prints
nothing else.

The usage message is shown, and $? is 1, where more than one sub-command is
given, since the command takes at most one argument.

See also
--------

* :doc:`pinmon<pinmon>` for the other UniPhier command which reports what the
  board worked out before U-Boot started
* :doc:`ddr<../ti/ddr>` for the unrelated Texas Instruments command of the
  same name, which exercises the DRAM rather than reporting the PHY
* :doc:`meminfo<../meminfo>` for where the DRAM this PHY drives starts and how
  much of it there is
