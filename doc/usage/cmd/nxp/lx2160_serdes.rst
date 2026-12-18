.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: lx2160_serdes (command)

lx2160_serdes command
=====================

Synopsis
--------

::

    lx2160_serdes status
    lx2160_serdes status <serdes>

Description
-----------

The lx2160_serdes command prints the live protocol configuration of the
28G-Lynx SerDes blocks of an NXP LX2160A or LX2162A. It changes nothing: it
reads the blocks' registers and reports what they say.

The reason the command exists is that the Reset Configuration Word is not
the whole story. The Service Processor latches a SerDes protocol number from
the RCW before U-Boot runs, and fsl_serdes_init() builds its map of DPMAC
ports from that number, but a PBI sequence — or U-Boot's own hwconfig
``serdes1:`` handling — can split a port afterwards, turning one 100G port
into four 25G ones. The protocol number does not change when that happens,
so the only way to see the real arrangement is to read the SerDes block.

With no SerDes number the command reports all of them in turn, separated by
a blank line: three on the LX2160A and two on the LX2162A, which has no
SerDes 3. With a number, 1, 2 or 3, it reports that one alone.

For each block it prints, in order:

* the block's number and the address of its register window

* the protocol number the RCW latched, with the raw RCWSR field it came
  from, and a reminder that this is the pre-PBI view

* the port grouping, worked out from the PORT_LN0_B bit of each lane's
  LNmGCR0: a group is a run of lanes with one master, so ``[LNA-LND]`` is a
  four-lane port and ``[LNA]`` is a one-lane port. This is the line which
  shows whether a split happened. A lane claimed by no master is counted at
  the end of the line, which means the registers are not self-consistent

* the three protocol-converter configuration registers PCCC (SXGMII/XFI),
  PCCD (25G) and PCCE (40G, 50G and 100G), raw and decoded, including
  whether a 100G converter has its lanes reversed

* one block per lane A to H: LNmGCR0 with the port-master bits, the protocol
  selection and the interface width, then the transmit and receive reset
  control registers with their request, done, halt, stop and disable bits

Example
-------

Reading the first SerDes of an LX2160A carrying two 100G CAUI-4 ports, so
lanes A to D are one port and lanes E to H another. The lane listing is
shown for the first lane only; the other seven follow the same form::

    => lx2160_serdes status 1
    SerDes 1 @ 0x01ea0000
      RCWSR29  raw=0x0013 -> protocol 19
               this is what the Service Processor latched before the PBI ran,
               and what fsl_serdes_init() built its DPMAC map from.
      port grouping (PORT_LN0_B)  [LNA-LND] [LNE-LNH]
      protocol converters
          PCCC    00000000  (SXGMII/XFI)
          PCCD    00000000  (E25G)  none enabled
          PCCE    00001100  (E40G/E50G/E100G)  E100Ga=1 E100Gb=1
      lane 0 (LNA)
          GCR0    000100d4  PORT_RST_LEFT=0 PORT_LN0_B=1 (follows a master lane)
                            PROTO_SEL=1a (25GBase-R/KR, 50GAUI2, 100G CAUI4) IF_WIDTH=4 (40-bit)
          TRSTCTL 40000000  [ RST_DONE ]
          RRSTCTL 40000000  [ RST_DONE ]

After the 100G to 4x 25G split of the first port, the grouping line and the
converters are what change, while the protocol number above them does not::

      port grouping (PORT_LN0_B)  [LNA] [LNB] [LNC] [LND] [LNE-LNH]
      protocol converters
          PCCC    00000000  (SXGMII/XFI)
          PCCD    11110000  (E25G)  E25Ga=1 E25Gb=1 E25Gc=1 E25Gd=1
          PCCE    00000100  (E40G/E50G/E100G)  E100Ga=0 E100Gb=1

A SerDes number the part does not have is refused::

    => lx2160_serdes status 4
    SerDes must be 1, 2 or 3

Configuration
-------------

The command is part of the board code rather than of a command Kconfig
symbol of its own, and is present on every LX2160A and LX2162A board under
board/nxp/lx2160a.

Return value
------------

The return value $? is 0 (true) if a report was printed, and 1 (false) for a
SerDes number outside the range the part has. A missing or unrecognised
sub-command gives the usage message, and $? is 1 as well.

See also
--------

* :doc:`lane_bank` for the LS1021A-TWR, where the lane assignment is chosen
  by a CPLD and the command changes it rather than reporting it
* :doc:`cpld_cmd` for the P2041RDB, whose CPLD multiplexes four SerDes lanes
* :doc:`dpll_info` for the other read-only diagnostic on an LX2160A board,
  which reports the DPLLs driving the SerDes reference clocks
