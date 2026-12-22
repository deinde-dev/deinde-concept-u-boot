.. SPDX-License-Identifier: GPL-2.0+

.. index::
   single: reginfo (command)

reginfo command
===============

Synopsis
--------

::

    reginfo

Description
-----------

The reginfo command shows the state of the registers which set up the memory
map and the buses of a PowerPC SoC. It takes no arguments: an option is
refused with the usage message and any other extra argument is ignored.

Which registers are shown depends on the SoC, since each has its own set and
each is read directly from the hardware:

MPC85xx
    the TLB1 (CAM) entries, which map the virtual addresses U-Boot runs at
    onto physical ones; the local access windows, where CONFIG_FSL_LAW is
    enabled; the local bus controller registers, where CONFIG_FSL_LBC is
    enabled; and the Integrated Flash Controller registers, where
    CONFIG_FSL_IFC is enabled

MPC8xx
    the IMMR, the System Interface Unit registers, the memory controller
    registers and the system integration timers

Each TLB entry is shown as its validity (V), its effective page number (EPN),
its real page number (RPN) and the size of the region it maps. An invalid
entry is shown as well, with the contents it happens to hold.

Example
-------

This is qemu-ppce500, which has neither local access windows nor an Integrated
Flash Controller, so the TLB entries and the local bus controller registers are
all it shows::

    => reginfo
    TLBCAM entries
    entry 00: V: 1 EPN 0xe0000000 RPN 0xfe0000000 size:1 MiB
    entry 01: V: 1 EPN 0x00000000 RPN 0x00000000 size:64 MiB
    entry 02: V: 1 EPN 0x04000000 RPN 0x04000000 size:64 MiB
    entry 03: V: 1 EPN 0xf0000000 RPN 0xf00000000 size:64 MiB
    entry 04: V: 1 EPN 0x80000000 RPN 0xc00000000 size:256 MiB
    entry 05: V: 1 EPN 0x90000000 RPN 0xc10000000 size:256 MiB
    entry 06: V: 1 EPN 0xa0000000 RPN 0xfe1000000 size:64 KiB
    entry 07: V: 1 EPN 0xf4000000 RPN 0xf04000000 size:64 MiB
    entry 08: V: 0 EPN 0x00f00000 RPN 0x00f00000 size:1 KiB
    entry 09: V: 0 EPN 0x00f00000 RPN 0x00f00000 size:1 KiB
    entry 10: V: 0 EPN 0x00000000 RPN 0x00000000 size:1 KiB
    entry 11: V: 0 EPN 0x00f00000 RPN 0x00f00000 size:1 KiB
    entry 12: V: 0 EPN 0x00f00000 RPN 0x00f00000 size:1 KiB
    entry 13: V: 0 EPN 0xe0000000 RPN 0xfe0000000 size:1 MiB
    entry 14: V: 0 EPN 0x00000000 RPN 0x00000000 size:1 KiB
    entry 15: V: 0 EPN 0x00000000 RPN 0x00000000 size:1 KiB

    Local Bus Controller Registers
    BR0	0x00000000	OR0	0x00000000
    BR1	0x00000000	OR1	0x00000000
    BR2	0x00000000	OR2	0x00000000
    BR3	0x00000000	OR3	0x00000000
    BR4	0x00000000	OR4	0x00000000
    BR5	0x00000000	OR5	0x00000000
    BR6	0x00000000	OR6	0x00000000
    BR7	0x00000000	OR7	0x00000000
    LBCR	0x00000000	LCRR	0x00000000

The entries differ from one board to the next, since each board maps the
memory and the devices it has.

Configuration
-------------

The command is only available if CONFIG_CMD_REGINFO=y, which needs
CONFIG_PPC=y: the registers it shows belong to the PowerPC SoCs.

Return value
------------

The return value $? is 0 (true), unless an option is given, in which case the
command shows its usage message and $? is 1 (false).

See also
--------

* :doc:`addrmap<addrmap>` for the same TLB entries as a virtual-to-physical
  address map, with the invalid ones left out
* :doc:`bdinfo<bdinfo>` for the addresses U-Boot itself keeps, rather than the
  registers which map them
* :doc:`md<md>` for reading a register whose address is known
* :doc:`siuinfo<powerpc/siuinfo>`, :doc:`memcinfo<powerpc/memcinfo>`,
  :doc:`carinfo<powerpc/carinfo>` and :doc:`iopinfo<powerpc/iopinfo>` for the
  MPC8xx registers one group at a time
* :doc:`kgdb<kgdb>` for the CPU's own registers, which a debugger reads
  rather than this command
